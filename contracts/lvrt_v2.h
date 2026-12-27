/* Proposed ABI v2, specification only; not implemented by backend_runtime ABI v1.
 * Buffers use the byte formats in 04-异步Runtime与ABI.md, not native struct layout.
 * All lengths are bytes. No returned buffer/pointer survives an API call.
 */
#ifndef LVDSL_RUNTIME_V2_H
#define LVDSL_RUNTIME_V2_H
#include <stdint.h>
#ifdef _WIN32
#define LV2_CALL __cdecl
#else
#define LV2_CALL
#endif
#ifdef __cplusplus
extern "C" {
#endif
enum LV2_Status {
    LV2_OK=0, LV2_EMPTY=1, LV2_PENDING=2, LV2_DUPLICATE=3,
    LV2_BAD_HANDLE=-1, LV2_PROTOCOL=-2, LV2_BAD_SCHEMA=-3,
    LV2_NOT_READY=-4, LV2_QUEUE_FULL=-5, LV2_BUFFER_SMALL=-6,
    LV2_STOPPING=-7, LV2_TOO_OLD=-8, LV2_ALREADY_RUNNING=-9,
    LV2_OWNER_THREAD=-10, LV2_UI_APPLY_FAILED=-11, LV2_INTERNAL=-12
};
enum LV2_StopMode { LV2_CANCEL_PENDING=0, LV2_DRAIN_ACCEPTED=1 };
uint32_t LV2_CALL LV2_AbiVersion(void); /* returns 2 */
int32_t LV2_CALL LV2_Start(const uint8_t *manifest_utf8, uint32_t length,
                         uint32_t *handle);
int32_t LV2_CALL LV2_Query(uint32_t handle, uint8_t *json_utf8,
                         uint32_t capacity, uint32_t *required_length);
int32_t LV2_CALL LV2_Push(uint32_t handle, const uint8_t *event_bytes,
                        uint32_t length);
#ifdef LV2_ENABLE_TESTING
/* Test-profile-only typed signal injection; no production export. */
int32_t LV2_CALL LV2_TestPush(uint32_t handle, const uint8_t *event_bytes,
                            uint32_t length);
#endif
int32_t LV2_CALL LV2_PeekOutput(uint32_t handle, uint64_t *batch_id,
                              uint32_t *record_count, uint32_t *byte_count);
int32_t LV2_CALL LV2_CopyOutput(uint32_t handle, uint64_t batch_id,
                              uint8_t *out, uint32_t capacity,
                              uint32_t *required_length);
int32_t LV2_CALL LV2_AckOutput(uint32_t handle, uint64_t batch_id,
                             uint32_t applied_prefix, int32_t result);
int32_t LV2_CALL LV2_RequestStop(uint32_t handle, uint32_t mode);
int32_t LV2_CALL LV2_Finalize(uint32_t handle);
/* Optional ABI2 snapshot extension. IDs are scoped to the handle. Read is
 * bounded and non-consuming. Release invalidates the ID; Finalize reclaims all. */
int32_t LV2_CALL LV2_ReadGraph(uint32_t handle,uint64_t snapshot_id,uint32_t offset,uint32_t count,double*out,uint32_t capacity,uint32_t*required);
int32_t LV2_CALL LV2_ReleaseGraph(uint32_t handle,uint64_t snapshot_id);
#ifdef __cplusplus
}
#endif
#endif
