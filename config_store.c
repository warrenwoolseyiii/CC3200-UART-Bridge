#include "simplelink.h"
#include "config_codec.h"
#include "config_store.h"

#define CONFIG_FILE_NAME "/cfg/bridge.cfg"

/* Save replaces the file: the old file is deleted, then created and written.
 * A power loss between delete and write loses the saved config (defaults are used at boot). */
int config_save(const uart_cfg_t *cfg)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uint32_t token = 0;
    _i32 handle = -1;
    _i32 ret;
    int result = 0;

    if (!config_codec_valid(cfg))
        return CONFIG_STORE_ERR_INVALID;
    config_codec_encode(cfg, buf);

    if (sl_Start(NULL, NULL, NULL) < 0)
        return CONFIG_STORE_ERR_START;

    (void)sl_FsDel((const _u8 *)CONFIG_FILE_NAME, 0);

    ret = sl_FsOpen((const _u8 *)CONFIG_FILE_NAME,
                    FS_MODE_OPEN_CREATE(CONFIG_CODEC_SIZE,
                                        _FS_FILE_OPEN_FLAG_NO_SIGNATURE_TEST |
                                        _FS_FILE_OPEN_FLAG_COMMIT),
                    &token, &handle);
    if (ret < 0) {
        result = CONFIG_STORE_ERR_OPEN;
    } else if (sl_FsWrite(handle, 0, buf, CONFIG_CODEC_SIZE) != CONFIG_CODEC_SIZE) {
        result = CONFIG_STORE_ERR_WRITE;
    }

    if (ret >= 0 && sl_FsClose(handle, NULL, NULL, 0) < 0 && result == 0)
        result = CONFIG_STORE_ERR_CLOSE;

    sl_Stop(0);
    return result;
}

bool config_load(uart_cfg_t *cfg)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uint32_t token = 0;
    _i32 handle = -1;
    uart_cfg_t loaded;
    bool ok = false;

    if (sl_Start(NULL, NULL, NULL) < 0)
        return false;

    if (sl_FsOpen((const _u8 *)CONFIG_FILE_NAME, FS_MODE_OPEN_READ, &token, &handle) >= 0) {
        if (sl_FsRead(handle, 0, buf, CONFIG_CODEC_SIZE) == CONFIG_CODEC_SIZE &&
            config_codec_decode(buf, CONFIG_CODEC_SIZE, &loaded) == CONFIG_CODEC_OK) {
            *cfg = loaded;
            ok = true;
        }
        (void)sl_FsClose(handle, NULL, NULL, 0);
    }

    sl_Stop(0);
    return ok;
}

int config_erase(void)
{
    _i16 ret;

    if (sl_Start(NULL, NULL, NULL) < 0)
        return -1;
    ret = sl_FsDel((const _u8 *)CONFIG_FILE_NAME, 0);
    sl_Stop(0);

    return (ret == 0 || ret == SL_FS_ERR_FILE_NOT_EXISTS) ? 0 : -1;
}

bool config_exists(void)
{
    SlFsFileInfo_t info;
    bool found;

    if (sl_Start(NULL, NULL, NULL) < 0)
        return false;
    found = sl_FsGetInfo((const _u8 *)CONFIG_FILE_NAME, 0, &info) == 0;
    sl_Stop(0);
    return found;
}
