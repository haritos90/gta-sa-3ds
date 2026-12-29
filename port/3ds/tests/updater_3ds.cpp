// Host unit tests for CIA-only GitHub Releases updater and staged replace
#include "persistence_3ds.h"
#include "updater_3ds.h"
#include "updater_core_3ds.h"
#include "updater_roots_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

bool AppendChunk(const uint8_t *data, size_t size, void *user)
{
    std::string *out = (std::string *)user;
    out->append((const char *)data, size);
    return true;
}

void TestSemVer()
{
    PortUpdateVersion v;
    CHECK(PortUpdateParseVersion("v0.1.0", &v));
    CHECK(v.major == 0 && v.minor == 1 && v.patch == 0 && v.prerelease[0] == '\0');
    CHECK(PortUpdateParseVersion("1.2.3-rc.2+meta", &v));
    CHECK(v.major == 1 && v.minor == 2 && v.patch == 3 && strcmp(v.prerelease, "rc.2") == 0);

    CHECK(!PortUpdateParseVersion("", &v));
    CHECK(!PortUpdateParseVersion("01.2.3", &v));
    CHECK(!PortUpdateParseVersion("v1.2", &v));
    CHECK(!PortUpdateParseVersion("not-a-ver", &v));

    CHECK(PortUpdateIsNewer("0.1.0", "v0.1.1"));
    CHECK(PortUpdateIsNewer("0.1.0", "v0.2.0"));
    CHECK(PortUpdateIsNewer("0.2.0-rc.2", "0.2.0-rc.10"));
    CHECK(PortUpdateIsNewer("0.2.0-rc.1", "0.2.0"));
    CHECK(!PortUpdateIsNewer("0.2.0", "0.2.0-rc.1"));
    CHECK(!PortUpdateIsNewer("0.2.0", "v0.2.0+abc"));
    CHECK(!PortUpdateIsNewer("0.2.0", "0.1.9"));
    CHECK(PortUpdateIsNewer("0.6.1", "v1.0.0"));
    CHECK(!PortUpdateIsNewer("1.0.0", "v0.6.1"));
    CHECK(PortUpdateIsNewer("1.0.0", "v1.0.1"));
}

void TestReleaseJson()
{
    const char *json =
        "{"
        "\"url\":\"https:\\/\\/api.github.com\\/repos\\/haritos90\\/gta-sa-3ds\\/releases\\/1\","
        "\"tag_name\":\"v0.2.0\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"author\":{\"login\":\"haritos90\",\"id\":123},"
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-link.3dsx\",\"size\":6186598,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.0/gtasa-3ds-link.3dsx\"},"
        "  {\"name\":\"gtasa-3ds-link.cia\",\"size\":6200000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.0/gtasa-3ds-link.cia\"},"
        "  {\"name\":\"SHA256SUMS\",\"size\":256,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.0/SHA256SUMS\"},"
        "  {\"name\":\"gtasa-3ds-link.3dsx.sha256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.0/gtasa-3ds-link.3dsx.sha256\"}"
        "]"
        "}";

    PortUpdateReleaseInfo rel;
    CHECK(PortUpdateParseReleaseJson(json, strlen(json), &rel));
    CHECK(strcmp(rel.tag, "v0.2.0") == 0);
    CHECK(strcmp(rel.version, "0.2.0") == 0);
    CHECK(!rel.draft && !rel.prerelease);
    CHECK(strcmp(rel.assetName, "gtasa-3ds-link.cia") == 0);
    CHECK(strcmp(rel.assetUrl, "https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.0/gtasa-3ds-link.cia") == 0);
    CHECK(rel.assetSize == 6200000u);
    CHECK(strcmp(rel.checksumName, "SHA256SUMS") == 0);

    // Releases containing only 3DSX assets leave CIA fields empty so updater ignores them.
    const char *dsxOnly =
        "{"
        "\"tag_name\":\"v0.2.1\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-link.3dsx\",\"size\":6186598,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.1/gtasa-3ds-link.3dsx\"},"
        "  {\"name\":\"gtasa-3ds-link.3dsx.sha256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.1/gtasa-3ds-link.3dsx.sha256\"},"
        "  {\"name\":\"SHA256SUMS\",\"size\":256,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.2.1/SHA256SUMS\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(dsxOnly, strlen(dsxOnly), &rel));
    CHECK(strcmp(rel.tag, "v0.2.1") == 0);
    CHECK(strcmp(rel.version, "0.2.1") == 0);
    CHECK(rel.assetName[0] == '\0');
    CHECK(rel.assetUrl[0] == '\0');
    CHECK(rel.assetSize == 0u);
    CHECK(rel.checksumName[0] == '\0');
    CHECK(rel.checksumUrl[0] == '\0');

    // Non-CIA per-file checksums listed first must not shadow the manifest for CIA builds.
    const char *reordered =
        "{"
        "\"tag_name\":\"v0.3.0\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-link.3dsx.sha256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.0/gtasa-3ds-link.3dsx.sha256\"},"
        "  {\"name\":\"texcache-convert-linux.tar.gz.sha256\",\"size\":96,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.0/texcache-convert-linux.tar.gz.sha256\"},"
        "  {\"name\":\"gtasa-3ds-link.cia\",\"size\":6300000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.0/gtasa-3ds-link.cia\"},"
        "  {\"name\":\"sha256sums.txt\",\"size\":256,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.0/sha256sums.txt\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(reordered, strlen(reordered), &rel));
    CHECK(strcmp(rel.assetName, "gtasa-3ds-link.cia") == 0);
    CHECK(strcmp(rel.checksumName, "sha256sums.txt") == 0);

    // Reject non-CIA per-file checksums when no manifest or CIA checksum is published.
    const char *wrongChecksumOnly =
        "{"
        "\"tag_name\":\"v0.3.2\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-link.3dsx.sha256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.2/gtasa-3ds-link.3dsx.sha256\"},"
        "  {\"name\":\"gtasa-3ds-link.cia\",\"size\":6350000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.2/gtasa-3ds-link.cia\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(wrongChecksumOnly, strlen(wrongChecksumOnly), &rel));
    CHECK(strcmp(rel.assetName, "gtasa-3ds-link.cia") == 0);
    CHECK(rel.checksumName[0] == '\0');
    CHECK(rel.checksumUrl[0] == '\0');

    // Exact CIA checksum listed before the package asset still wins over manifest.
    const char *exactFirst =
        "{"
        "\"tag_name\":\"v0.3.1\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-link.cia.sha256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.1/gtasa-3ds-link.cia.sha256\"},"
        "  {\"name\":\"SHA256SUMS\",\"size\":256,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.1/SHA256SUMS\"},"
        "  {\"name\":\"gtasa-3ds-link.cia\",\"size\":6400000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.3.1/gtasa-3ds-link.cia\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(exactFirst, strlen(exactFirst), &rel));
    CHECK(strcmp(rel.checksumName, "gtasa-3ds-link.cia.sha256") == 0);

    // Match CIA and checksum asset extensions without case sensitivity.
    const char *upperCase =
        "{"
        "\"tag_name\":\"v0.4.0\","
        "\"draft\":false,"
        "\"prerelease\":true,"
        "\"assets\":["
        "  {\"name\":\"GTASA-3DS.CIA\",\"size\":6500000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.4.0/GTASA-3DS.CIA\"},"
        "  {\"name\":\"GTASA-3DS.CIA.SHA256\",\"size\":90,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.4.0/GTASA-3DS.CIA.SHA256\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(upperCase, strlen(upperCase), &rel));
    CHECK(rel.prerelease && !rel.draft);
    CHECK(strcmp(rel.assetName, "GTASA-3DS.CIA") == 0);
    CHECK(strcmp(rel.checksumName, "GTASA-3DS.CIA.SHA256") == 0);

    const char *bad = "{\"tag_name\":\"bad\",\"assets\":[]}";
    CHECK(!PortUpdateParseReleaseJson(bad, strlen(bad), &rel));

    // Extract clean release notes from GitHub body while stripping QR/install/checksum boilerplate.
    const char *withBody =
        "{"
        "\"tag_name\":\"v0.4.2\","
        "\"draft\":false,"
        "\"prerelease\":false,"
        "\"body\":\"## Highlights Since `v0.4.1`\\n\\n"
        "- **Master Shadows:** Disable all cast shadows.\\n"
        "- **Controls:** Smoother [C-Stick](https://example.com) response \\u2014 zero jump.\\n\\n"
        "### Install via FBI QR Code\\n\\n![QR](https://example.com/qr.png)\\n"
        "<details><summary>Guides</summary>Hidden</details>\\n### SHA-256 Checksums\\nabc\","
        "\"assets\":["
        "  {\"name\":\"gtasa-3ds-v0.4.2.cia\",\"size\":4500000,"
        "   \"browser_download_url\":\"https://github.com/haritos90/gta-sa-3ds/releases/download/v0.4.2/gtasa-3ds-v0.4.2.cia\"}"
        "]"
        "}";
    CHECK(PortUpdateParseReleaseJson(withBody, strlen(withBody), &rel));
    CHECK(strstr(rel.releaseNotes, "Highlights Since v0.4.1") != NULL);
    CHECK(strstr(rel.releaseNotes, "- Master Shadows: Disable all cast shadows.") != NULL);
    CHECK(strstr(rel.releaseNotes, "- Controls: Smoother C-Stick response - zero jump.") != NULL);
    CHECK(strstr(rel.releaseNotes, "https://example.com") == NULL);
    CHECK(strstr(rel.releaseNotes, "Install via FBI") == NULL);
    CHECK(strstr(rel.releaseNotes, "SHA-256") == NULL);
    CHECK(strstr(rel.releaseNotes, "<details") == NULL);

    // Handle null body cleanly without failing release parsing.
    const char *nullBody =
        "{\"tag_name\":\"v0.4.3\",\"draft\":false,\"prerelease\":false,\"body\":null,\"assets\":[]}";
    CHECK(PortUpdateParseReleaseJson(nullBody, strlen(nullBody), &rel));
    CHECK(rel.releaseNotes[0] == '\0');

    // Truncate very long notes cleanly within a small output buffer.
    char tiny[48];
    CHECK(PortUpdateFormatReleaseNotes("- First bullet line\n- Second much longer bullet line that overflows",
                                       tiny, sizeof(tiny)));
    CHECK(strlen(tiny) < sizeof(tiny));
    CHECK(strstr(tiny, "...") != NULL);
}

void TestUrlAndHttp()
{
    PortUpdateUrl url;
    CHECK(PortUpdateParseUrl("https://api.github.com/repos/haritos90/gta-sa-3ds/releases/latest", &url));
    CHECK(strcmp(url.host, "api.github.com") == 0);
    CHECK(url.port == 443);
    CHECK(strcmp(url.path, "/repos/haritos90/gta-sa-3ds/releases/latest") == 0);

    CHECK(PortUpdateParseUrl("https://cdn.example.org:8443/pkg?sig=1", &url));
    CHECK(strcmp(url.host, "cdn.example.org") == 0);
    CHECK(url.port == 8443);
    CHECK(strcmp(url.path, "/pkg?sig=1") == 0);

    // Reject plaintext HTTP downgrades
    CHECK(!PortUpdateParseUrl("http://github.com/file.cia", &url));
    CHECK(!PortUpdateParseUrl("https://:443/bad", &url));

    const char *redir =
        "HTTP/1.1 302 Found\r\n"
        "Location: https://objects.githubusercontent.com/release/gtasa.cia?tok=abc\r\n"
        "Content-Length: 0\r\n\r\n";
    PortUpdateHttpHeader hdr;
    CHECK(PortUpdateParseHttpHeader(redir, strlen(redir), &hdr));
    CHECK(hdr.statusCode == 302);
    CHECK(hdr.hasContentLength && hdr.contentLength == 0);
    CHECK(strcmp(hdr.location, "https://objects.githubusercontent.com/release/gtasa.cia?tok=abc") == 0);

    const char *chunkedHdr =
        "HTTP/1.1 200 OK\r\n"
        "Transfer-Encoding: chunked\r\n\r\n";
    CHECK(PortUpdateParseHttpHeader(chunkedHdr, strlen(chunkedHdr), &hdr));
    CHECK(hdr.statusCode == 200 && hdr.chunked && !hdr.hasContentLength);

    // Status lines without reason phrase or using short HTTP version prefix
    const char *noReason404 = "HTTP/1.1 404\r\nContent-Length: 23\r\n\r\n";
    CHECK(PortUpdateParseHttpHeader(noReason404, strlen(noReason404), &hdr));
    CHECK(hdr.statusCode == 404 && hdr.hasContentLength && hdr.contentLength == 23);

    const char *shortHttp200 = "HTTP/2 200\r\n\r\n";
    CHECK(PortUpdateParseHttpHeader(shortHttp200, strlen(shortHttp200), &hdr));
    CHECK(hdr.statusCode == 200);

    const char *badStatus = "HTTP/1.1 2000 OK\r\n\r\n";
    CHECK(!PortUpdateParseHttpHeader(badStatus, strlen(badStatus), &hdr));

    // Byte-by-byte chunked stream decoding
    const char *wire = "5;ext=1\r\nHello\r\n7\r\n, 3DS!\n\r\n0\r\n\r\n";
    PortUpdateChunkDecoder dec;
    PortUpdateChunkInit(&dec);
    std::string body;
    for (size_t i = 0; i < strlen(wire); i++)
        CHECK(PortUpdateChunkFeed(&dec, (const uint8_t *)(wire + i), 1, AppendChunk, &body));
    CHECK(dec.done && !dec.error);
    CHECK(body == "Hello, 3DS!\n");
}

void TestSha256AndReplace()
{
    PortUpdateSha256 sha;
    uint8_t digest[32];
    char hex[65];

    // NIST empty vector
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);

    // NIST "abc" vector
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, (const uint8_t *)"abc", 3);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);

    // Match named entry in SHA256SUMS
    const char *sums =
        "0000000000000000000000000000000000000000000000000000000000000000  other.cia\n"
        "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD *dist/gtasa-3ds-link.cia\n";
    char found[65];
    CHECK(PortUpdateFindSha256(sums, "gtasa-3ds-link.cia", found));
    CHECK(strcmp(found, hex) == 0);
    CHECK(!PortUpdateFindSha256(sums, "missing.cia", found));

    // Single bare hash file
    CHECK(PortUpdateFindSha256("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n",
                               "gtasa-3ds-link.cia", found));
    CHECK(strcmp(found, hex) == 0);

    // Exercise 55-byte, 56-byte, 64-byte, and 112-byte padding and block boundaries.
    const char *nist56 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, (const uint8_t *)nist56, 56);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);

    const char *nist112 =
        "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno"
        "ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, (const uint8_t *)nist112, 112);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1") == 0);

    // Feed 56-byte and 112-byte vectors in uneven chunks across block boundaries.
    const size_t smallChunks[] = {1, 7, 13, 3, 19, 11, 2};
    PortUpdateSha256Init(&sha);
    for (size_t off = 0, step = 0; off < 56; step++) {
        size_t take = smallChunks[step % (sizeof(smallChunks) / sizeof(smallChunks[0]))];
        if (take > 56 - off)
            take = 56 - off;
        PortUpdateSha256Update(&sha, (const uint8_t *)(nist56 + off), take);
        off += take;
    }
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);

    PortUpdateSha256Init(&sha);
    for (size_t off = 0; off < 112; off++)
        PortUpdateSha256Update(&sha, (const uint8_t *)(nist112 + off), 1);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1") == 0);

    // Verify 55-byte single-block and 64-byte full-block padding transitions.
    uint8_t aBuf[257];
    memset(aBuf, 'a', sizeof(aBuf));
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, aBuf, 55);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318") == 0);

    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, aBuf, 64);
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb") == 0);

    // NIST one million 'a' vector fed in uneven multi-block chunks.
    const size_t streamChunks[] = {1, 17, 63, 64, 65, 127, 128, 257};
    PortUpdateSha256Init(&sha);
    size_t remaining = 1000000;
    for (size_t step = 0; remaining > 0; step++) {
        size_t take = streamChunks[step % (sizeof(streamChunks) / sizeof(streamChunks[0]))];
        if (take > remaining)
            take = remaining;
        PortUpdateSha256Update(&sha, aBuf, take);
        remaining -= take;
    }
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    CHECK(strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);

    // Verify atomic staged CIA file replacement via PortPersistReplace.
    char tmpl[] = "/tmp/updater_3ds_test_XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    if (!dir)
        return;
    std::string target = std::string(dir) + "/gtasa-3ds-0.2.0.cia";
    std::string tmp = target + ".tmp";
    FILE *f = fopen(target.c_str(), "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite("old-binary", 1, 10, f);
        fclose(f);
    }
    f = fopen(tmp.c_str(), "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite("abc", 1, 3, f);
        fclose(f);
    }
    CHECK(PortPersistReplace(tmp.c_str(), target.c_str(), true));

    char readBuf[16];
    memset(readBuf, 0, sizeof(readBuf));
    f = fopen(target.c_str(), "rb");
    CHECK(f != NULL);
    if (f) {
        size_t n = fread(readBuf, 1, sizeof(readBuf) - 1, f);
        fclose(f);
        CHECK(n == 3 && strcmp(readBuf, "abc") == 0);
    }
    struct stat st;
    CHECK(stat(tmp.c_str(), &st) != 0);
    CHECK(stat((target + ".bak").c_str(), &st) != 0);
    unlink(target.c_str());
    rmdir(dir);
}

void TestReleaseChannels()
{
    CHECK(PortUpdateVersionIsPrerelease("2.0.0-unstable"));
    CHECK(PortUpdateVersionIsPrerelease("v1.9.0-rc.1"));
    CHECK(PortUpdateVersionIsPrerelease("1.9.0-alpha.2+build.5"));
    CHECK(!PortUpdateVersionIsPrerelease("1.9.0"));
    CHECK(!PortUpdateVersionIsPrerelease("v2.0.0+meta"));
    CHECK(!PortUpdateVersionIsPrerelease(""));
    CHECK(!PortUpdateVersionIsPrerelease("not-a-ver"));

    char footer[128];
    CHECK(PortUpdateFormatVersionFooter("1.8.2", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.8.2 (Stable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("v1.8.2", "Estable", "Inestable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.8.2 (Estable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("  \tv1.8.2  ", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.8.2 (Stable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("\n v1.8.2 \r\n", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.8.2 (Stable)") == 0);
    CHECK(PortUpdateFormatVersionFooter(" \tV2.1.0-rc.1\r\n", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.1.0-rc.1 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("2.1.0-unstable", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.1.0 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("2.1.0-UNSTABLE", "Estable", "Inestable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.1.0 (Inestable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("2.1.0-unstable+build.7", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.1.0 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("2.1.0-rc.1", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.1.0-rc.1 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("0.1.0-alpha.123456789012345678901234567890", "Stable", "Unstable", footer,
                                        sizeof(footer)));
    CHECK(strcmp(footer, "v0.1.0-alpha.123456789012345678901234567890 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("0.1.0-alpha.1234567890123456789012345678901234567890+build.7", "Stable",
                                        "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v0.1.0-alpha.1234567890123456789012345678901234567890 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("1.2.3-foo bar", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.2.3-foo bar") == 0);
    CHECK(PortUpdateFormatVersionFooter("2.0.0-rc_1", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v2.0.0-rc_1 (Unstable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("1.2", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.2") == 0);
    CHECK(PortUpdateFormatVersionFooter("custom-dev", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "custom-dev") == 0);
    CHECK(PortUpdateFormatVersionFooter("", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v0.0.0 (Stable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("   \t  ", "Stable", "Unstable", footer, sizeof(footer)));
    CHECK(strcmp(footer, "v0.0.0 (Stable)") == 0);
    CHECK(PortUpdateFormatVersionFooter("1.8.2", NULL, NULL, footer, sizeof(footer)));
    CHECK(strcmp(footer, "v1.8.2 (Stable)") == 0);
    CHECK(!PortUpdateFormatVersionFooter("1.8.2", "Stable", "Unstable", footer, 4));
    CHECK(!PortUpdateFormatVersionFooter("1.8.2", "Stable", "Unstable", NULL, sizeof(footer)));
    CHECK(!PortUpdateFormatVersionFooter("1.8.2", "Stable", "Unstable", footer, 0));

    PortUpdateReleaseInfo rel;
    memset(&rel, 0, sizeof(rel));
    strcpy(rel.tag, "v1.9.0");
    strcpy(rel.version, "1.9.0");
    CHECK(PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_UNSTABLE));

    rel.draft = true;
    CHECK(!PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(!PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_UNSTABLE));

    rel.draft = false;
    rel.prerelease = true;
    strcpy(rel.tag, "v2.0.0-unstable");
    strcpy(rel.version, "2.0.0-unstable");
    CHECK(!PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_UNSTABLE));

    // Prerelease SemVer suffix is rejected on Stable even if GitHub flag is false.
    rel.prerelease = false;
    CHECK(!PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(PortUpdateReleaseMatchesChannel(&rel, PORT_UPDATE_CHANNEL_UNSTABLE));

    const char *singleStable =
        "{\"tag_name\":\"v1.9.0\",\"draft\":false,\"prerelease\":false,\"assets\":["
        "{\"name\":\"gtasa-3ds-v1.9.0.cia\",\"size\":123,"
        "\"browser_download_url\":\"https://example.com/gtasa-3ds-v1.9.0.cia\"}]}";
    CHECK(PortUpdateParseReleaseListJson(singleStable, strlen(singleStable), PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(strcmp(rel.tag, "v1.9.0") == 0);
    CHECK(PortUpdateParseReleaseListJson(singleStable, strlen(singleStable), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.tag, "v1.9.0") == 0);

    const char *singlePre =
        "{\"tag_name\":\"v2.0.0-unstable\",\"draft\":false,\"prerelease\":true,\"assets\":[]}";
    CHECK(PortUpdateParseReleaseListJson(singlePre, strlen(singlePre), PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(rel.tag[0] == '\0');
    CHECK(PortUpdateParseReleaseListJson(singlePre, strlen(singlePre), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.tag, "v2.0.0-unstable") == 0);

    const char *singleBadTag = "{\"message\":\"Not Found\"}";
    CHECK(!PortUpdateParseReleaseListJson(singleBadTag, strlen(singleBadTag), PORT_UPDATE_CHANNEL_STABLE, &rel));

    const char *emptyArr = " \n [] \r\n ";
    CHECK(PortUpdateParseReleaseListJson(emptyArr, strlen(emptyArr), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(rel.tag[0] == '\0');

    const char *draftOnly =
        "[{\"tag_name\":\"v2.0.0\",\"draft\":true,\"prerelease\":false,\"assets\":[]}]";
    CHECK(PortUpdateParseReleaseListJson(draftOnly, strlen(draftOnly), PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(rel.tag[0] == '\0');
    CHECK(PortUpdateParseReleaseListJson(draftOnly, strlen(draftOnly), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(rel.tag[0] == '\0');

    // Array scan skips non-SemVer tags and drafts, picking highest matching SemVer.
    const char *mixedArr =
        "["
        "{\"tag_name\":\"nightly\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
        "{\"tag_name\":\"v9.0.0\",\"draft\":true,\"prerelease\":false,\"assets\":[]},"
        "{\"tag_name\":\"v2.0.0-rc.2\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
        "{\"tag_name\":\"v1.9.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]},"
        "{\"tag_name\":\"v2.0.0-unstable\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
        "{\"tag_name\":\"v1.10.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]},"
        "{\"tag_name\":\"v2.0.0-rc.10\",\"draft\":false,\"prerelease\":true,\"assets\":[]}"
        "]";
    CHECK(PortUpdateParseReleaseListJson(mixedArr, strlen(mixedArr), PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(strcmp(rel.tag, "v1.10.0") == 0);
    CHECK(PortUpdateParseReleaseListJson(mixedArr, strlen(mixedArr), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.tag, "v2.0.0-unstable") == 0);

    // Unstable automatically graduates to a higher stable release.
    const char *graduatedArr =
        "["
        "{\"tag_name\":\"v2.0.0-unstable\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
        "{\"tag_name\":\"v2.0.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]},"
        "{\"tag_name\":\"v1.9.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]}"
        "]";
    CHECK(PortUpdateParseReleaseListJson(graduatedArr, strlen(graduatedArr), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.tag, "v2.0.0") == 0 && !rel.prerelease);
    CHECK(PortUpdateParseReleaseListJson(graduatedArr, strlen(graduatedArr), PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(strcmp(rel.tag, "v2.0.0") == 0);

    CHECK(!PortUpdateParseReleaseListJson("[{", 2, PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(!PortUpdateParseReleaseListJson("[123]", 5, PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    const char *trailingComma = "[{\"tag_name\":\"v1.0.0\",}]";
    CHECK(!PortUpdateParseReleaseListJson(trailingComma, strlen(trailingComma), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    const char *trailingObj = "{\"tag_name\":\"v1.0.0\"} trailing";
    CHECK(!PortUpdateParseReleaseListJson(trailingObj, strlen(trailingObj), PORT_UPDATE_CHANNEL_STABLE, &rel));
    const char *trailingArr = "[{\"tag_name\":\"v1.0.0\"}] trailing";
    CHECK(!PortUpdateParseReleaseListJson(trailingArr, strlen(trailingArr), PORT_UPDATE_CHANNEL_STABLE, &rel));

    CHECK(!PortUpdateParseReleaseListJson(NULL, 0, PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(!PortUpdateParseReleaseListJson("", 0, PORT_UPDATE_CHANNEL_STABLE, &rel));
    CHECK(!PortUpdateParseReleaseListJson("   ", 3, PORT_UPDATE_CHANNEL_UNSTABLE, &rel));

    const char *nonObjAfterValid = "[{\"tag_name\":\"v1.0.0\"},123]";
    CHECK(!PortUpdateParseReleaseListJson(nonObjAfterValid, strlen(nonObjAfterValid), PORT_UPDATE_CHANNEL_STABLE,
                                          &rel));
    const char *nullAfterValid = "[{\"tag_name\":\"v1.0.0\"},null]";
    CHECK(!PortUpdateParseReleaseListJson(nullAfterValid, strlen(nullAfterValid), PORT_UPDATE_CHANNEL_UNSTABLE,
                                          &rel));

    // Non-SemVer metadata matches neither track.
    PortUpdateReleaseInfo nonSemver;
    memset(&nonSemver, 0, sizeof(nonSemver));
    strcpy(nonSemver.tag, "nightly");
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_UNSTABLE));
    nonSemver.tag[0] = '\0';
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_UNSTABLE));
    strcpy(nonSemver.tag, "v1.2");
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_STABLE));
    CHECK(!PortUpdateReleaseMatchesChannel(&nonSemver, PORT_UPDATE_CHANNEL_UNSTABLE));

    // Prerelease versions longer than 31 characters preserve full text and ordering.
    const char *longPreArr =
        "["
        "{\"tag_name\":\"v2.0.0-alpha.1234567890123456789012345\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
        "{\"tag_name\":\"v2.0.0-alpha.1234567890123456789012346\",\"draft\":false,\"prerelease\":true,\"assets\":[]}"
        "]";
    CHECK(PortUpdateParseReleaseListJson(longPreArr, strlen(longPreArr), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.version, "2.0.0-alpha.1234567890123456789012346") == 0);

    // Truncated tag_name, asset name, and asset URL are rejected or skipped cleanly.
    const char *truncTag =
        "[{\"tag_name\":\"v2.0.0-alpha.123456789012345678901234567890123456\",\"draft\":false,\"prerelease\":true,"
        "\"assets\":[]},{\"tag_name\":\"v1.9.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]}]";
    CHECK(PortUpdateParseReleaseListJson(truncTag, strlen(truncTag), PORT_UPDATE_CHANNEL_UNSTABLE, &rel));
    CHECK(strcmp(rel.tag, "v1.9.0") == 0);

    std::string longAssetName(100, 'a');
    longAssetName += ".cia";
    std::string longAssetUrl = "https://example.com/" + std::string(2060, 'u') + ".cia";
    std::string truncAssetsJson =
        "{\"tag_name\":\"v2.0.0\",\"draft\":false,\"prerelease\":false,\"assets\":["
        "{\"name\":\"" + longAssetName + "\",\"size\":10,\"browser_download_url\":\"https://example.com/a.cia\"},"
        "{\"name\":\"longurl.cia\",\"size\":10,\"browser_download_url\":\"" + longAssetUrl + "\"},"
        "{\"name\":\"valid.cia\",\"size\":99,\"browser_download_url\":\"https://example.com/valid.cia\"}"
        "]}";
    CHECK(PortUpdateParseReleaseJson(truncAssetsJson.c_str(), truncAssetsJson.size(), &rel));
    CHECK(strcmp(rel.assetName, "valid.cia") == 0);
    CHECK(strcmp(rel.assetUrl, "https://example.com/valid.cia") == 0);
    CHECK(rel.assetSize == 99u);

    PortUpdateStatus status;
    memset(&status, 0, sizeof(status));
    CHECK(sizeof(rel.version) == 65);
    CHECK(sizeof(status.currentVersion) == 65);
    CHECK(sizeof(status.latestVersion) == 65);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_STABLE);
    CHECK(!status.isDowngrade);
}

void TestStatusAndRoots()
{
    PortUpdateStatus status;
    memset(&status, 0, sizeof(status));
    CHECK(!status.customBranding);
    status.customBranding = true;
    CHECK(status.customBranding);

    const char *p = GTASA_3DS_UPDATER_ROOT_CAS;
    int beginCount = 0;
    int endCount = 0;
    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----\n")) != NULL) {
        beginCount++;
        p += 28;
    }
    p = GTASA_3DS_UPDATER_ROOT_CAS;
    while ((p = strstr(p, "-----END CERTIFICATE-----\n")) != NULL) {
        endCount++;
        p += 26;
    }
    CHECK(beginCount == 12 && endCount == 12);
    CHECK(GTASA_3DS_UPDATER_ROOT_CAS[sizeof(GTASA_3DS_UPDATER_ROOT_CAS) - 1] == '\0');

    // Check which updater states expose the main-menu update entry.
    const PortUpdateState shown[] = {
        PORT_UPDATE_AVAILABLE,
        PORT_UPDATE_STAGED_CIA,
        PORT_UPDATE_READY_RESTART
    };
    const PortUpdateState hidden[] = {
        PORT_UPDATE_IDLE,
        PORT_UPDATE_CHECKING,
        PORT_UPDATE_UP_TO_DATE,
        PORT_UPDATE_DOWNLOADING,
        PORT_UPDATE_VERIFYING,
        PORT_UPDATE_INSTALLING,
        PORT_UPDATE_ERROR
    };
    for (size_t i = 0; i < sizeof(shown) / sizeof(shown[0]); i++)
        CHECK(PortUpdateShowsMainMenuEntry(shown[i]));
    for (size_t i = 0; i < sizeof(hidden) / sizeof(hidden[0]); i++)
        CHECK(!PortUpdateShowsMainMenuEntry(hidden[i]));

    CHECK(!PortUpdateAutoRestartElapsed(0, 5000, 1000));
    CHECK(!PortUpdateAutoRestartElapsed(1000, 1999, 1000));
    CHECK(PortUpdateAutoRestartElapsed(1000, 2000, 1000));
    CHECK(PortUpdateAutoRestartElapsed(1000, 2500, 1000));
    CHECK(!PortUpdateAutoRestartElapsed(1000, 999, 1000));

    // Verify one-shot restart marker creation, trailing-slash handling, and consumption.
    CHECK(!PortUpdateWriteRestartSkipMarker(NULL));
    CHECK(!PortUpdateWriteRestartSkipMarker(""));
    CHECK(!PortUpdateConsumeRestartSkipMarker(NULL));
    CHECK(!PortUpdateConsumeRestartSkipMarker(""));

    char markerTmpl[] = "/tmp/updater_restart_marker_XXXXXX";
    char *markerDir = mkdtemp(markerTmpl);
    CHECK(markerDir != NULL);
    if (markerDir) {
        std::string withSlash = std::string(markerDir) + "/";
        CHECK(!PortUpdateConsumeRestartSkipMarker(markerDir));
        CHECK(PortUpdateWriteRestartSkipMarker(withSlash.c_str()));
        struct stat markerSt;
        std::string markerPath = std::string(markerDir) + "/update-restart.flag";
        CHECK(stat(markerPath.c_str(), &markerSt) == 0);
        CHECK(PortUpdateConsumeRestartSkipMarker(markerDir));
        CHECK(stat(markerPath.c_str(), &markerSt) != 0);
        CHECK(!PortUpdateConsumeRestartSkipMarker(withSlash.c_str()));
        rmdir(markerDir);
    }
}

}  // namespace

const char *PortGameUserDirectory() { return "/tmp"; }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
void PortDiagReport(const char *, const char *) {}

int main()
{
    TestSemVer();
    TestReleaseJson();
    TestReleaseChannels();
    TestUrlAndHttp();
    TestSha256AndReplace();
    TestStatusAndRoots();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
