#ifndef GTASA_3DS_BANNER_REPACK_H
#define GTASA_3DS_BANNER_REPACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_BANNER_CERT_CHAIN_SIZE 0x0A00u
#define PORT_BANNER_SMDH_SIZE 0x36C0u
#define PORT_BANNER_META_SIZE 0x3AC0u
#define PORT_BANNER_CIA_HEADER_SIZE 0x2020u
#define PORT_BANNER_TICKET_SIZE 0x0350u
#define PORT_BANNER_TMD_SINGLE_SIZE 0x0B34u

/* Fixed-width status type keeps ABI identical across short-enum and 32-bit-enum units. */
typedef int32_t PortBannerStatus;

#define PORT_BANNER_OK 0
#define PORT_BANNER_ERR_INVALID_ARG (-1)
#define PORT_BANNER_ERR_IO_READ (-2)
#define PORT_BANNER_ERR_IO_WRITE (-3)
#define PORT_BANNER_ERR_OUT_OF_MEMORY (-4)
#define PORT_BANNER_ERR_BAD_CIA (-5)
#define PORT_BANNER_ERR_BAD_NCCH (-6)
#define PORT_BANNER_ERR_ENCRYPTED (-7)
#define PORT_BANNER_ERR_BAD_EXEFS (-8)
#define PORT_BANNER_ERR_BAD_ROMFS (-9)
#define PORT_BANNER_ERR_TITLE_MISMATCH (-10)
#define PORT_BANNER_ERR_VERSION_OVERFLOW (-11)
#define PORT_BANNER_ERR_BAD_DIFF (-12)
#define PORT_BANNER_ERR_MISSING_CERTS (-13)
#define PORT_BANNER_ERR_NOT_CIA (-14)
#define PORT_BANNER_ERR_NO_LUMA (-15)
#define PORT_BANNER_ERR_QUERY_VERSION (-16)
#define PORT_BANNER_ERR_PXI (-17)
#define PORT_BANNER_ERR_AM_START (-18)
#define PORT_BANNER_ERR_AM_FINISH (-19)

typedef bool (*PortBannerReadAtFn)(void *ctx, uint64_t offset, void *dst, size_t len);
typedef bool (*PortBannerWriteFn)(void *ctx, const void *src, size_t len);
typedef void (*PortBannerProgressFn)(uint64_t done, uint64_t total, void *ctx);

typedef struct {
    PortBannerReadAtFn readAt;
    void *ctx;
    uint64_t size;
} PortBannerReadStream;

typedef struct {
    PortBannerWriteFn write;
    void *ctx;
} PortBannerWriteStream;

/* Monotonic TMD version selectors prevent equal-version and downgrade AM rejections. */
bool PortBannerNextTmdVersion(uint16_t installedVersion, uint16_t *outNextVersion);
bool PortBannerSelectUpdaterTmdVersion(uint16_t releaseVersion, bool haveInstalledVersion,
                                       uint16_t installedVersion, uint16_t *outVersion);

/* Extract the ordered 0xA00-byte CIA certificate chain from a DIFF certs.db stream. */
PortBannerStatus PortBannerExtractCertChainFromDiff(const PortBannerReadStream *diffStream,
                                                    uint8_t outCerts[PORT_BANNER_CERT_CHAIN_SIZE]);

/* Build an unsigned single-content CIA from a raw decrypted NCCH and certificate chain. */
PortBannerStatus PortBannerBuildPatchedCiaFromNcch(const PortBannerReadStream *ncchStream,
                                                   const uint8_t certChain[PORT_BANNER_CERT_CHAIN_SIZE],
                                                   uint64_t titleId, uint16_t tmdVersion,
                                                   const uint8_t *banner, uint32_t bannerSize,
                                                   const uint8_t *icon, uint32_t iconSize,
                                                   const PortBannerWriteStream *outStream,
                                                   PortBannerProgressFn progressCb, void *progressCtx);

/* Patch ExeFS banner, ExeFS icon, Meta SMDH, and version of an existing CIA stream. */
PortBannerStatus PortBannerPatchCiaStream(const PortBannerReadStream *ciaStream,
                                          uint64_t expectedTitleId, bool haveInstalledVersion,
                                          uint16_t installedVersion,
                                          const uint8_t *banner, uint32_t bannerSize,
                                          const uint8_t *icon, uint32_t iconSize,
                                          const PortBannerWriteStream *outStream,
                                          PortBannerProgressFn progressCb, void *progressCtx);

/* 3DS system bridge implemented under libctru short-enum ABI in banner_repack_sys_3ds.c. */
bool PortBannerSysIsInstalledCia(uint64_t expectedTitleId);
bool PortBannerSysHasLumaPxi(void);
bool PortBannerSysQueryTmdVersion(uint64_t titleId, uint16_t *outVersion);
bool PortBannerSysReadCertChain(uint8_t outCerts[PORT_BANNER_CERT_CHAIN_SIZE]);
PortBannerStatus PortBannerSysSelfRepack(uint64_t titleId,
                                         const uint8_t *banner, uint32_t bannerSize,
                                         const uint8_t *icon, uint32_t iconSize,
                                         PortBannerProgressFn cb, void *cbCtx,
                                         uint32_t *outResult);
PortBannerStatus PortBannerSysInstallPatchedCiaFile(const char *ciaPath, uint64_t expectedTitleId,
                                                    bool haveInstalledVer, uint16_t installedVer,
                                                    const uint8_t *banner, uint32_t bannerSize,
                                                    const uint8_t *icon, uint32_t iconSize,
                                                    PortBannerProgressFn cb, void *cbCtx,
                                                    uint32_t *outResult);

#ifdef __cplusplus
}
#endif

#endif
