/* Writing IFF ILBM pictures (for the tile template of Options > Graphics set). */
#ifndef IFF_ILBM_H
#define IFF_ILBM_H

#define ILBM_HIRES 0x8000UL                         /* CAMG view mode bits */
#define ILBM_LACE  0x0004UL
#define ILBM_EHB   0x0080UL

/* chunky: w * h colour numbers (0 .. 2^depth - 1); w a multiple of 16; cmap: ncol colours R,G,B; camg 0 = no CAMG chunk.
 * The body is packed with ByteRun1. Returns 1 when the file was written whole. */
int ilbm_write(const char *path, const unsigned char *chunky, int w, int h, int depth, const unsigned char *cmap, int ncol,
               unsigned long camg);

#endif
