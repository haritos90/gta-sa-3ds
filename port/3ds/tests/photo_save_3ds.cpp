// Host test for JPegCompressScreenToFile error logging, cleanup, and libjpeg fatal error recovery.
#include <errno.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>

typedef uint8_t uint8;
typedef int32_t int32;
typedef intptr_t s_native;
typedef int boolean;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define JCS_RGB 2
#define JDCT_FLOAT 2
#define JMSG_LENGTH_MAX 200
#define FILEMGR_DIR_NAME_SIZE 260
#define JPEG_BUFFER_SIZE 60
#define JPEG_BYTES_PER_PIXEL 4
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8

static int failures;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                                                             \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

struct RwCamera {};
struct RwImage {
    int width;
    int height;
    uint8 *cpPixels;
};

struct jpeg_common_struct;
typedef jpeg_common_struct *j_common_ptr;
struct jpeg_compress_struct;
typedef jpeg_compress_struct *j_compress_ptr;

struct jpeg_error_mgr {
    void (*error_exit)(j_common_ptr cinfo);
    void (*format_message)(j_common_ptr cinfo, char *buffer);
    int msg_code;
};

struct jpeg_destination_mgr {
    unsigned char *next_output_byte;
    size_t free_in_buffer;
    void (*init_destination)(j_compress_ptr cinfo);
    boolean (*empty_output_buffer)(j_compress_ptr cinfo);
    void (*term_destination)(j_compress_ptr cinfo);
};

struct jpeg_common_struct {
    jpeg_error_mgr *err;
};

struct jpeg_compress_struct {
    jpeg_error_mgr *err;
    jpeg_destination_mgr *dest;
    int in_color_space;
    int image_width;
    int image_height;
    int input_components;
    int dct_method;
    int next_scanline;
    void *mem;
};

static unsigned char jpegBuffer[JPEG_BUFFER_SIZE];
static s_native gFileId;

static int s_events;
static int s_failures;
static std::string s_lastOp;
static std::string s_lastDetail;
static int s_lastErrno;
static int s_imageDestroyCount;
static int s_destroyCompressCount;
static int s_openCount;
static int s_closeCount;
static int s_deleteCount;
static std::string s_deletedPath;
static int s_moveCount;

static bool s_grabReturnsNull;
static bool s_openFails;
static bool s_writeFails;
static bool s_closeFails;
static bool s_moveFails;
static bool s_oomOnStart;
static bool s_oomOnWrite;
static bool s_formatNoErrors;

static std::vector<unsigned char> s_written;
static RwImage s_image;
static uint8 s_pixels[4 * 4 * JPEG_BYTES_PER_PIXEL];

void PortDiagEvent(const char *event, const char *detail)
{
    s_events++;
    s_lastOp = event ? event : "";
    s_lastDetail = detail ? detail : "";
}

void PortDiagFailure(const char *op, const char *path, int error)
{
    s_failures++;
    s_lastOp = op ? op : "";
    s_lastDetail = path ? path : "";
    s_lastErrno = error;
}

static RwImage *RsGrabScreen(RwCamera *)
{
    if (s_grabReturnsNull)
        return NULL;
    s_image.width = 4;
    s_image.height = 4;
    s_image.cpPixels = s_pixels;
    return &s_image;
}

static void RwImageDestroy(RwImage *) { s_imageDestroyCount++; }

static int DeleteFileA(const char *path)
{
    s_deleteCount++;
    s_deletedPath = path ? path : "";
    return 1;
}

static int MoveFileExA(const char *, const char *, int)
{
    s_moveCount++;
    if (s_moveFails) {
        errno = EACCES;
        return 0;
    }
    return 1;
}

struct CFileMgr {
    static s_native OpenFile(const char *, const char *)
    {
        s_openCount++;
        if (s_openFails) {
            errno = EROFS;
            return 0;
        }
        return (s_native)1;
    }
    static int32 Write(s_native, char *data, int32 size)
    {
        if (s_writeFails) {
            errno = ENOSPC;
            return size / 2;
        }
        s_written.insert(s_written.end(), (unsigned char *)data, (unsigned char *)data + size);
        return size;
    }
    static int GetErrorReadWrite(s_native) { return s_writeFails ? 1 : 0; }
    static int32 CloseFile(s_native)
    {
        s_closeCount++;
        if (s_closeFails) {
            errno = EIO;
            return EOF;
        }
        return 0;
    }
};

static void StubFormatMessage(j_common_ptr cinfo, char *buffer)
{
    if (s_formatNoErrors)
        snprintf(buffer, JMSG_LENGTH_MAX, "No errors");
    else
        snprintf(buffer, JMSG_LENGTH_MAX, "Insufficient memory (case %d)", cinfo->err->msg_code);
}

static void StubDefaultErrorExit(j_common_ptr)
{
    // If the handler was not overridden, fail the test instead of terminating the runner.
    printf("FAIL: default error_exit invoked\n");
    failures++;
    abort();
}

static jpeg_error_mgr *jpeg_std_error(jpeg_error_mgr *err)
{
    err->error_exit = StubDefaultErrorExit;
    err->format_message = StubFormatMessage;
    err->msg_code = 0;
    return err;
}

static void jpeg_create_compress(j_compress_ptr cinfo) { cinfo->mem = (void *)1; }
static void jpeg_set_defaults(j_compress_ptr) {}
static void jpeg_start_compress(j_compress_ptr cinfo, boolean)
{
    if (s_oomOnStart) {
        cinfo->err->msg_code = 53;
        (*cinfo->err->error_exit)((j_common_ptr)cinfo);
    }
    cinfo->next_scanline = 0;
    (*cinfo->dest->init_destination)(cinfo);
}
static int jpeg_write_scanlines(j_compress_ptr cinfo, unsigned char **, int)
{
    if (s_oomOnWrite) {
        cinfo->err->msg_code = 54;
        (*cinfo->err->error_exit)((j_common_ptr)cinfo);
    }
    if (cinfo->dest->free_in_buffer < 20)
        (*cinfo->dest->empty_output_buffer)(cinfo);
    memset(cinfo->dest->next_output_byte, 0x42, 20);
    cinfo->dest->next_output_byte += 20;
    cinfo->dest->free_in_buffer -= 20;
    cinfo->next_scanline++;
    return 1;
}
static void jpeg_finish_compress(j_compress_ptr cinfo) { (*cinfo->dest->term_destination)(cinfo); }
static void jpeg_destroy_compress(j_compress_ptr cinfo)
{
    if (cinfo->mem) {
        s_destroyCompressCount++;
        cinfo->mem = NULL;
    }
}

#ifndef JERR_OUT_OF_MEMORY
#define JERR_OUT_OF_MEMORY 55
#endif
#ifndef ERREXIT
#define ERREXIT(cinfo, code)                                                                                           \
    do {                                                                                                               \
        (cinfo)->err->msg_code = (code);                                                                               \
        (*(cinfo)->err->error_exit)((j_common_ptr)(cinfo));                                                            \
    } while (0)
#endif

#define PLATFORM_3DS
#include "photo_save_source.inc"

static void Reset()
{
    s_events = 0;
    s_failures = 0;
    s_lastOp.clear();
    s_lastDetail.clear();
    s_lastErrno = 0;
    s_imageDestroyCount = 0;
    s_destroyCompressCount = 0;
    s_openCount = 0;
    s_closeCount = 0;
    s_deleteCount = 0;
    s_deletedPath.clear();
    s_moveCount = 0;
    s_grabReturnsNull = false;
    s_openFails = false;
    s_writeFails = false;
    s_closeFails = false;
    s_moveFails = false;
    s_oomOnStart = false;
    s_oomOnWrite = false;
    s_formatNoErrors = false;
    s_written.clear();
    gFileId = 0;
}

int main()
{
    RwCamera cam;

    // Normal save writes data, destroys resources, closes, and publishes atomically.
    Reset();
    JPegCompressScreenToFile(&cam, "Gallery\\gallery1.jpg");
    CHECK(s_events == 0 && s_failures == 0);
    CHECK(s_openCount == 1 && s_closeCount == 1 && s_moveCount == 1 && s_deleteCount == 0);
    CHECK(s_destroyCompressCount == 1 && s_imageDestroyCount == 1);
    CHECK(s_written.size() == 80);

    // Empty path and failed screen grab log an event and touch no file.
    Reset();
    JPegCompressScreenToFile(&cam, "");
    CHECK(s_events == 1 && s_openCount == 0);

    Reset();
    s_grabReturnsNull = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery2.jpg");
    CHECK(s_events == 1 && s_openCount == 0);

    // Open failure logs errno and destroys the grabbed image.
    Reset();
    s_openFails = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery3.jpg");
    CHECK(s_failures == 1 && s_lastOp == "photo save open" && s_lastErrno == EROFS);
    CHECK(s_imageDestroyCount == 1 && s_closeCount == 0 && s_moveCount == 0);

    // Write failure logs ENOSPC, removes temp file, and skips rename.
    Reset();
    s_writeFails = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery4.jpg");
    CHECK(s_failures == 1 && s_lastOp == "photo save write" && s_lastErrno == ENOSPC);
    CHECK(s_destroyCompressCount == 1 && s_imageDestroyCount == 1);
    CHECK(s_closeCount == 1 && s_moveCount == 0 && s_deleteCount == 1);
    CHECK(s_deletedPath == "Gallery\\gallery4.jpg.tmp");

    // Close failure logs EIO, removes temp file, and skips rename.
    Reset();
    s_closeFails = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery5.jpg");
    CHECK(s_failures == 1 && s_lastOp == "photo save close" && s_lastErrno == EIO);
    CHECK(s_moveCount == 0 && s_deleteCount == 1);

    // Rename failure logs EACCES and removes temp file.
    Reset();
    s_moveFails = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery6.jpg");
    CHECK(s_failures == 1 && s_lastOp == "photo save rename" && s_lastErrno == EACCES);
    CHECK(s_moveCount == 1 && s_deleteCount == 1);

    // Fatal libjpeg error during start or scanline write unwinds via longjmp and cleans up.
    Reset();
    s_oomOnStart = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery7.jpg");
    CHECK(s_events == 1 && s_lastOp == "photo save jpeg error");
    CHECK(s_lastDetail.find("Insufficient memory (case 53)") != std::string::npos);
    CHECK(s_destroyCompressCount == 1 && s_imageDestroyCount == 1);
    CHECK(s_closeCount == 1 && s_moveCount == 0 && s_deleteCount == 1 && gFileId == 0);

    Reset();
    s_oomOnWrite = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery8.jpg");
    CHECK(s_events == 1 && s_lastOp == "photo save jpeg error");
    CHECK(s_lastDetail.find("Insufficient memory (case 54)") != std::string::npos);
    CHECK(s_destroyCompressCount == 1 && s_imageDestroyCount == 1);
    CHECK(s_closeCount == 1 && s_moveCount == 0 && s_deleteCount == 1 && gFileId == 0);

    // Numeric message code is preserved even when format_message returns "No errors".
    Reset();
    s_oomOnStart = true;
    s_formatNoErrors = true;
    JPegCompressScreenToFile(&cam, "Gallery\\gallery9.jpg");
    CHECK(s_events == 1 && s_lastOp == "photo save jpeg error");
    CHECK(s_lastDetail.find("code=53") != std::string::npos);
    CHECK(s_lastDetail.find("No errors") != std::string::npos);
    CHECK(s_destroyCompressCount == 1 && s_imageDestroyCount == 1);
    CHECK(s_closeCount == 1 && s_moveCount == 0 && s_deleteCount == 1 && gFileId == 0);

    if (failures) {
        printf("photo_save_3ds: %d failed\n", failures);
        return 1;
    }
    printf("photo_save_3ds: ok\n");
    return 0;
}
