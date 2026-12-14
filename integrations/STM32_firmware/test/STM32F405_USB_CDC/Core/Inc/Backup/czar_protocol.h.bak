/*
 * CZAR protocol V1 - transport-independent framing and validation.
 * The parser consumes a byte stream; USB packet boundaries are not represented.
 */
#ifndef CZAR_PROTOCOL_H
#define CZAR_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CZAR_VERSION                  0x01U
#define CZAR_TYPE_REQUEST             0x01U
#define CZAR_TYPE_RESPONSE            0x02U

#define CZAR_STATUS_OK                0x00U
#define CZAR_STATUS_LENGTH_ERROR      0x01U
#define CZAR_STATUS_PAYLOAD_ERROR     0x02U
#define CZAR_STATUS_UNSUPPORTED_TYPE  0x03U
#define CZAR_STATUS_CRC_ERROR         0x04U

#define CZAR_MAGIC_SIZE               4U
#define CZAR_REQUEST_HEADER_SIZE      24U
#define CZAR_RESPONSE_HEADER_SIZE     25U
#define CZAR_CRC_SIZE                 4U
#define CZAR_MAX_PAYLOAD_SIZE         2048U
#define CZAR_REQUEST_MAX_FRAME_SIZE   (CZAR_REQUEST_HEADER_SIZE + CZAR_MAX_PAYLOAD_SIZE + CZAR_CRC_SIZE)
#define CZAR_RESPONSE_MAX_FRAME_SIZE  (CZAR_RESPONSE_HEADER_SIZE + CZAR_MAX_PAYLOAD_SIZE + CZAR_CRC_SIZE)

typedef struct
{
    uint8_t version;
    uint8_t type;
    uint32_t session_id;
    uint32_t sequence;
    uint16_t payload_len;
    uint64_t android_tx_ns;
    const uint8_t *payload;
    uint8_t status;
} CzarRequest;

typedef struct
{
    uint8_t buffer[CZAR_REQUEST_MAX_FRAME_SIZE];
    uint16_t length;

    /* Cumulative diagnostics. Resetting parser state does not clear them. */
    uint32_t discarded_bytes;
    uint32_t malformed_length_count;
    uint32_t crc_error_count;
    uint32_t unsupported_version_count;
    uint32_t dispatched_frame_count;
    uint32_t discontinuity_count;
} CzarParser;

typedef void (*CzarFrameHandler)(void *context, const CzarRequest *request);

uint32_t Czar_Crc32(const uint8_t *data, size_t length);

void CzarParser_Init(CzarParser *parser);
void CzarParser_Reset(CzarParser *parser);

/*
 * Notify the parser that upstream bytes were lost. Partial-frame state is
 * discarded; the discontinuity counter is incremented.
 */
void CzarParser_NotifyDiscontinuity(CzarParser *parser);

/*
 * Feed arbitrary stream chunks. The callback is synchronous; request->payload
 * points into parser->buffer and is valid only for the duration of the callback.
 *
 * CRC-invalid structurally plausible candidates emit CRC_ERROR. CRC-valid
 * zero-length requests emit LENGTH_ERROR. Unsupported frame types emit
 * UNSUPPORTED_TYPE. PAYLOAD bytes are opaque to this transport parser.
 * CRC-valid unsupported versions are silently discarded. Lengths above 2048
 * are rejected without a response and trigger byte-wise resynchronization.
 */
void CzarParser_Feed(CzarParser *parser,
                     const uint8_t *data,
                     size_t length,
                     CzarFrameHandler handler,
                     void *context);

/*
 * Build a response using the caller-selected response payload. The response
 * payload may differ in content and length from the request payload.
 * CRC_ERROR and LENGTH_ERROR must carry zero payload. Other status/payload
 * semantics are selected by the application adapter.
 * Returns frame length, or zero on invalid arguments/capacity/semantics.
 */
size_t Czar_BuildResponse(uint8_t *destination,
                          size_t destination_capacity,
                          const CzarRequest *request,
                          uint32_t stm32_rx_us,
                          uint32_t stm32_tx_us,
                          const uint8_t *response_payload,
                          uint16_t response_payload_len);

#ifdef __cplusplus
}
#endif

#endif /* CZAR_PROTOCOL_H */
