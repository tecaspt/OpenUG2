/* Standalone test tool for the EA movie reader and VP6 decoder.
 *   vp6_test scan <movie.vp6>...          container sanity (packet counts / sizes)
 *   vp6_test info <movie.vp6>             header summary
 * Never reads or writes game data other than the file named on the command line. */
#include "ea_movie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmd_scan(int argc, char **argv)
{
    int bad = 0, i;

    for (i = 0; i < argc; i++) {
        ea_movie *m = ea_movie_open_file(argv[i]);
        ea_packet p;
        uint32_t key = 0, delta = 0, adata = 0, other = 0;
        uint32_t vmax = 0, vmin = 0xffffffffu;
        uint64_t vbytes = 0, abytes = 0;
        int r;
        const char *base = strrchr(argv[i], '/');

        base = base ? base + 1 : argv[i];
        if (!m) {
            printf("%-20s OPEN FAILED\n", base);
            bad++;
            continue;
        }
        while ((r = ea_movie_next(m, &p)) > 0) {
            switch (p.type) {
            case EA_PKT_VIDEO_KEY:
            case EA_PKT_VIDEO_DELTA:
                if (p.type == EA_PKT_VIDEO_KEY)
                    key++;
                else
                    delta++;
                vbytes += p.size;
                if (p.size > vmax)
                    vmax = p.size;
                if (p.size < vmin)
                    vmin = p.size;
                break;
            case EA_PKT_AUDIO_DATA:
                adata++;
                abytes += p.size;
                break;
            default:
                other++;
                break;
            }
        }
        {
            int ok = (r == 0) && (key + delta == ea_movie_frame_count(m)) && key >= 1 &&
                     vmax <= ea_movie_max_chunk(m) + 8 && ea_movie_fps(m) > 1.0 &&
                     ea_movie_fps(m) < 121.0;
            printf("%-20s %4dx%-4d %6.3ffps hdr_frames=%-5u key=%-3u delta=%-5u audio=%-5u other=%u "
                   "vmin=%u vmax=%u(max_chunk=%u) vbytes=%llu abytes=%llu %s\n",
                   base, ea_movie_width(m), ea_movie_height(m), ea_movie_fps(m), ea_movie_frame_count(m),
                   key, delta, adata, other, vmin == 0xffffffffu ? 0 : vmin, vmax, ea_movie_max_chunk(m),
                   (unsigned long long)vbytes, (unsigned long long)abytes, ok ? "OK" : "BAD");
            if (!ok)
                bad++;
        }
        ea_movie_close(m);
    }
    printf("scan: %d files, %d bad\n", argc, bad);
    return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "scan"))
        return cmd_scan(argc - 2, argv + 2);
    fprintf(stderr, "usage: %s scan <movie.vp6>...\n", argv[0]);
    return 2;
}
