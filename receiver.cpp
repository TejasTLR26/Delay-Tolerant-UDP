#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/select.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/time.h>
#include <map>

#pragma pack(push, 1)
struct Packet {
    uint32_t seq;
    uint8_t payload[160];
    uint8_t prev_payload[160];
};

struct HarnessFrame {
    uint32_t seq;
    uint8_t payload[160];
};
#pragma pack(pop)

void set_nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

long long current_time_ms() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

#define SIZE 1024

struct Frame {
    bool valid;
    uint32_t seq;
    uint8_t data[160];
};

Frame buffer[SIZE];
bool forwarded[SIZE];
std::map<uint32_t, long long> missing_detected_time;
std::map<uint32_t, long long> last_nack_time;
uint32_t max_seq_received = 0;
bool has_received_any = false;

void save_frame(uint32_t seq, const uint8_t* payload, int out_fd, struct sockaddr_in& player) {
    uint32_t idx = seq % SIZE;
    if (!buffer[idx].valid || (int32_t)(seq - buffer[idx].seq) > 0) {
        buffer[idx].valid = true;
        buffer[idx].seq = seq;
        memcpy(buffer[idx].data, payload, 160);
        forwarded[idx] = false;
    }
    
    // Immediately forward if not already forwarded
    if (buffer[idx].valid && buffer[idx].seq == seq && !forwarded[idx]) {
        HarnessFrame out_pkt;
        out_pkt.seq = htonl(seq);
        memcpy(out_pkt.payload, buffer[idx].data, 160);
        sendto(out_fd, &out_pkt, sizeof(out_pkt), 0, (struct sockaddr *)&player, sizeof player);
        forwarded[idx] = true;
    }
}

int main(void) {
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in in_addr = {0};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47002);
    in_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof in_addr) < 0) {
        perror("bind 47002");
        return 1;
    }
    set_nonblock(in_fd);

    int out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in player = {0};
    player.sin_family = AF_INET;
    player.sin_port = htons(47020);
    player.sin_addr.s_addr = inet_addr("127.0.0.1");

    int fb_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in fb_relay = {0};
    fb_relay.sin_family = AF_INET;
    fb_relay.sin_port = htons(47003);
    fb_relay.sin_addr.s_addr = inet_addr("127.0.0.1");
    
    memset(buffer, 0, sizeof(buffer));
    memset(forwarded, 0, sizeof(forwarded));

    while (true) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(in_fd, &fds);
        
        struct timeval tv = {0, 2000}; // 2ms timeout
        int nready = select(in_fd + 1, &fds, NULL, NULL, &tv);

        long long now = current_time_ms();

        if (nready > 0 && FD_ISSET(in_fd, &fds)) {
            unsigned char buf[2048];
            while (true) {
                ssize_t n = recvfrom(in_fd, buf, sizeof buf, 0, NULL, NULL);
                if (n <= 0) break;
                
                if (n == 164 || n == 324) {
                    Packet* pkt = (Packet*)buf;
                    uint32_t seq = ntohl(pkt->seq);
                    save_frame(seq, pkt->payload, out_fd, player);
                    
                    if (n == 324) {
                        save_frame(seq - 1, pkt->prev_payload, out_fd, player);
                    }
                    
                    if (!has_received_any) {
                        has_received_any = true;
                        max_seq_received = seq;
                    } else {
                        if ((int32_t)(seq - max_seq_received) > 0) {
                            max_seq_received = seq;
                        }
                    }
                }
            }
        }
        
        // NACK Logic
        if (has_received_any) {
            uint32_t start_seq = (max_seq_received > 200) ? (max_seq_received - 200) : 0;
            for (uint32_t s = start_seq; (int32_t)(s - max_seq_received) < 0; ++s) {
                uint32_t idx = s % SIZE;
                if (!buffer[idx].valid || buffer[idx].seq != s) {
                    // Frame missing
                    if (missing_detected_time.find(s) == missing_detected_time.end()) {
                         missing_detected_time[s] = now;
                    }
                    
                    long long detected = missing_detected_time[s];
                    int32_t gap = (int32_t)(max_seq_received - s);
                    bool should_nack = (now - detected > 8) || (gap > 3);
                    
                    if (should_nack) {
                        bool can_send_nack = true;
                        if (last_nack_time.count(s) && (now - last_nack_time[s] < 120)) {
                            can_send_nack = false; // rate limit NACKs (increased to 120ms)
                        }
                        if (can_send_nack) {
                            uint32_t nack_seq = htonl(s);
                            sendto(fb_fd, &nack_seq, 4, 0, (struct sockaddr *)&fb_relay, sizeof fb_relay);
                            last_nack_time[s] = now;
                        }
                    }
                } else {
                    // if it arrived, erase from missing map
                    missing_detected_time.erase(s);
                }
            }
        }
    }
    return 0;
}
