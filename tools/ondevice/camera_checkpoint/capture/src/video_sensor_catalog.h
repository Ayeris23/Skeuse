/* GPL-2.0-or-later. Read-only sensor configuration inventory.
 * Only indices 0 through 7, the bounded range containing previously
 * selected configurations (0,1,4,5,7). No sensor settings are written.
 * Decode only observed leading dimensions and a raw 16-bit field at
 * offset 0x0c (hypothesized Q8 nominal cadence; not a verified ABI).
 */
#ifndef SKEUSE_VIDEO_SENSOR_CATALOG_H
#define SKEUSE_VIDEO_SENSOR_CATALOG_H
#define VCATA_FLAG "/Library/SkeuSECameraRecovery-v1/flags/skeuse_video_sensor_catalog"
#define VCATA_COUNT 8u
#define VCATA_BYTES 0x74u
static inline uint32_t vcata_u16(const uint8_t *b,size_t n,size_t offset) {
    if(!b || offset>=n || n-offset<2)return 0;
    return (uint32_t)b[offset]|((uint32_t)b[offset+1]<<8);
}
#endif
