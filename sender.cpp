#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/select.h>
#include <fcntl.h>
#include <stdint.h>
#include <map>
#include <vector>

#pragma pack(push, 1)
struct HarnessFrame {
    uint32_t seq;
    uint8_t payload[160];
};

struct DataPacket {
    uint32_t seq;
    uint8_t payload[160];
};

struct PiggyPacket {
    uint32_t seq;
    uint8_t payload[160];
    uint8_t prev_payload[160];
};
#pragma pack(pop)

void set_nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}



struct FrameData {
    bool valid;
    uint32_t seq;
    uint8_t payload[160];
};

FrameData history[1024];

int main(void) {
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in in_addr = {0};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47010);
    in_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof in_addr) < 0) {
        perror("bind 47010");
        return 1;
    }
    set_nonblock(in_fd);

    int fb_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in fb_addr = {0};
    fb_addr.sin_family = AF_INET;
    fb_addr.sin_port = htons(47004);
    fb_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (bind(fb_fd, (struct sockaddr *)&fb_addr, sizeof fb_addr) < 0) {
        perror("bind 47004");
        return 1;
    }
    set_nonblock(fb_fd);

    int out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in relay = {0};
    relay.sin_family = AF_INET;
    relay.sin_port = htons(47001);
    relay.sin_addr.s_addr = inet_addr("127.0.0.1");

    memset(history, 0, sizeof(history));

    while (true) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(in_fd, &fds);
        FD_SET(fb_fd, &fds);
        
        int max_fd = (in_fd > fb_fd) ? in_fd : fb_fd;
        
        struct timeval tv = {0, 10000}; // 10ms
        int nready = select(max_fd + 1, &fds, NULL, NULL, &tv);
        if (nready < 0) continue;

        if (FD_ISSET(in_fd, &fds)) {
            unsigned char buf[2048];
            ssize_t n = recvfrom(in_fd, buf, sizeof buf, 0, NULL, NULL);
            if (n == 164) {
                HarnessFrame* hframe = (HarnessFrame*)buf;
                uint32_t seq = ntohl(hframe->seq);
                
                uint32_t idx = seq % 1024;
                history[idx].valid = true;
                history[idx].seq = seq;
                memcpy(history[idx].payload, hframe->payload, 160);

                uint32_t prev_idx = (seq - 1) % 1024;
                if (seq % 10 != 0 && seq > 0 && history[prev_idx].valid && history[prev_idx].seq == seq - 1) {
                    PiggyPacket pkt;
                    pkt.seq = htonl(seq);
                    memcpy(pkt.payload, hframe->payload, 160);
                    memcpy(pkt.prev_payload, history[prev_idx].payload, 160);
                    sendto(out_fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&relay, sizeof(relay));
                } else {
                    DataPacket pkt;
                    pkt.seq = htonl(seq);
                    memcpy(pkt.payload, hframe->payload, 160);
                    sendto(out_fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&relay, sizeof(relay));
                }
            }
        }

        if (FD_ISSET(fb_fd, &fds)) {
            unsigned char buf[64];
            while (true) {
                ssize_t n = recvfrom(fb_fd, buf, sizeof buf, 0, NULL, NULL);
                if (n <= 0) break;
                if (n == 4) {
                    uint32_t req_seq = ntohl(*(uint32_t*)buf);
                    uint32_t idx = req_seq % 1024;
                    if (history[idx].valid && history[idx].seq == req_seq) {
                        DataPacket pkt;
                        pkt.seq = htonl(req_seq);
                        memcpy(pkt.payload, history[idx].payload, 160);
                        sendto(out_fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&relay, sizeof(relay));
                    }
                }
            }
        }
    }
    return 0;
}
