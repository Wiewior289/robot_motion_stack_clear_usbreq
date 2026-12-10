#include "czar_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    unsigned int count;
    CzarRequest last;
    uint8_t payload_copy[CZAR_MAX_PAYLOAD_SIZE];
} TestCapture;

static void capture_frame(void *context, const CzarRequest *request)
{
    TestCapture *capture = (TestCapture *)context;

    capture->count++;
    capture->last = *request;

    if ((request->payload != NULL) && (request->payload_len > 0U))
    {
        (void)memcpy(capture->payload_copy, request->payload, request->payload_len);
        capture->last.payload = capture->payload_copy;
    }
}

static void test_fill_payload(uint8_t *payload,
                              uint16_t payload_len,
                              uint32_t session_id,
                              uint32_t sequence)
{
    uint16_t i;
    for (i = 0U; i < payload_len; i++)
    {
        payload[i] = (uint8_t)(session_id + (31UL * sequence) + (17UL * i));
    }
}

static uint8_t test_validate_payload(const uint8_t *payload,
                                     uint16_t payload_len,
                                     uint32_t session_id,
                                     uint32_t sequence)
{
    uint16_t i;
    if ((payload == NULL) || (payload_len == 0U)) return 0U;
    for (i = 0U; i < payload_len; i++)
    {
        if (payload[i] != (uint8_t)(session_id + (31UL * sequence) + (17UL * i)))
            return 0U;
    }
    return 1U;
}

static size_t make_request(uint8_t *out,
                           uint8_t version,
                           uint8_t type,
                           uint32_t session_id,
                           uint32_t sequence,
                           uint64_t android_tx_ns,
                           uint16_t payload_len,
                           const uint8_t *payload)
{
    uint32_t crc;
    size_t frame_len = (size_t)CZAR_REQUEST_HEADER_SIZE +
                       payload_len + CZAR_CRC_SIZE;

    out[0] = 0x43U;
    out[1] = 0x5AU;
    out[2] = 0x41U;
    out[3] = 0x52U;
    out[4] = version;
    out[5] = type;

    out[6] = (uint8_t)session_id;
    out[7] = (uint8_t)(session_id >> 8);
    out[8] = (uint8_t)(session_id >> 16);
    out[9] = (uint8_t)(session_id >> 24);

    out[10] = (uint8_t)sequence;
    out[11] = (uint8_t)(sequence >> 8);
    out[12] = (uint8_t)(sequence >> 16);
    out[13] = (uint8_t)(sequence >> 24);

    out[14] = (uint8_t)payload_len;
    out[15] = (uint8_t)(payload_len >> 8);

    out[16] = (uint8_t)android_tx_ns;
    out[17] = (uint8_t)(android_tx_ns >> 8);
    out[18] = (uint8_t)(android_tx_ns >> 16);
    out[19] = (uint8_t)(android_tx_ns >> 24);
    out[20] = (uint8_t)(android_tx_ns >> 32);
    out[21] = (uint8_t)(android_tx_ns >> 40);
    out[22] = (uint8_t)(android_tx_ns >> 48);
    out[23] = (uint8_t)(android_tx_ns >> 56);

    if ((payload_len > 0U) && (payload != NULL))
    {
        (void)memcpy(out + CZAR_REQUEST_HEADER_SIZE, payload, payload_len);
    }

    crc = Czar_Crc32(out + 4U, (size_t)(20U + payload_len));
    out[CZAR_REQUEST_HEADER_SIZE + payload_len] = (uint8_t)crc;
    out[CZAR_REQUEST_HEADER_SIZE + payload_len + 1U] = (uint8_t)(crc >> 8);
    out[CZAR_REQUEST_HEADER_SIZE + payload_len + 2U] = (uint8_t)(crc >> 16);
    out[CZAR_REQUEST_HEADER_SIZE + payload_len + 3U] = (uint8_t)(crc >> 24);

    return frame_len;
}

static void test_shared_golden_wire_vectors(void)
{
    /* Exact common vectors from Android stm32_usb_probe/CZAR_V1.md. */
    static const uint8_t expected_request[] = {
        0x43U,0x5AU,0x41U,0x52U,0x01U,0x01U,0x12U,0x34U,
        0x56U,0x78U,0x09U,0x0AU,0x0BU,0x0CU,0x02U,0x00U,
        0x01U,0x02U,0x03U,0x04U,0x05U,0x06U,0x07U,0x08U,
        0x29U,0x3AU,0xB9U,0x9EU,0xB1U,0x38U
    };
    static const uint8_t expected_response[] = {
        0x43U,0x5AU,0x41U,0x52U,0x01U,0x02U,0x12U,0x34U,
        0x56U,0x78U,0x09U,0x0AU,0x0BU,0x0CU,0x02U,0x00U,
        0x44U,0x33U,0x22U,0x11U,0x99U,0x33U,0x22U,0x11U,
        0x00U,0x29U,0x3AU,0x07U,0xDAU,0x90U,0x10U
    };
    uint8_t payload[2];
    uint8_t request_bytes[64];
    uint8_t response_bytes[64];
    CzarRequest request;
    size_t request_len;
    size_t response_len;

    test_fill_payload(payload, sizeof(payload), 0x78563412UL, 0x0C0B0A09UL);
    request_len = make_request(request_bytes, CZAR_VERSION, CZAR_TYPE_REQUEST,
                               0x78563412UL, 0x0C0B0A09UL,
                               0x0807060504030201ULL, sizeof(payload), payload);
    assert(request_len == sizeof(expected_request));
    assert(memcmp(request_bytes, expected_request, sizeof(expected_request)) == 0);

    (void)memset(&request, 0, sizeof(request));
    request.version = CZAR_VERSION;
    request.type = CZAR_TYPE_REQUEST;
    request.session_id = 0x78563412UL;
    request.sequence = 0x0C0B0A09UL;
    request.payload_len = (uint16_t)sizeof(payload);
    request.android_tx_ns = 0x0807060504030201ULL;
    request.payload = payload;
    request.status = CZAR_STATUS_OK;

    response_len = Czar_BuildResponse(response_bytes, sizeof(response_bytes),
                                       &request, 0x11223344UL, 0x11223399UL,
                                       payload, sizeof(payload));
    assert(response_len == sizeof(expected_response));
    assert(memcmp(response_bytes, expected_response, sizeof(expected_response)) == 0);
}

static void test_crc_vector(void)
{
    static const uint8_t text[] = "123456789";
    assert(Czar_Crc32(text, 9U) == 0xCBF43926UL);
}

static void test_payload_pattern(void)
{
    uint8_t payload[37];

    test_fill_payload(payload, (uint16_t)sizeof(payload), 0x11223344UL, 0x01020304UL);
    assert(test_validate_payload(payload, (uint16_t)sizeof(payload),
                                0x11223344UL, 0x01020304UL) == 1U);
    payload[11] ^= 0x01U;
    assert(test_validate_payload(payload, (uint16_t)sizeof(payload),
                                0x11223344UL, 0x01020304UL) == 0U);
    assert(test_validate_payload(payload, 0U, 1U, 1U) == 0U);
}

static void test_fragmented_frame(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[32];
    uint8_t frame[128];
    size_t frame_len;
    size_t i;

    test_fill_payload(payload, (uint16_t)sizeof(payload), 0x12345678UL, 7U);
    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             0x12345678UL, 7U, 0x0102030405060708ULL,
                             (uint16_t)sizeof(payload), payload);

    CzarParser_Init(&parser);
    for (i = 0U; i < frame_len; i++)
    {
        CzarParser_Feed(&parser, frame + i, 1U, capture_frame, &capture);
    }

    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
    assert(capture.last.session_id == 0x12345678UL);
    assert(capture.last.sequence == 7U);
    assert(capture.last.android_tx_ns == 0x0102030405060708ULL);
    assert(capture.last.payload_len == sizeof(payload));
    assert(memcmp(capture.payload_copy, payload, sizeof(payload)) == 0);
}

static void test_concatenated_frames(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload_a[5];
    uint8_t payload_b[9];
    uint8_t stream[128];
    size_t len_a;
    size_t len_b;

    test_fill_payload(payload_a, sizeof(payload_a), 1U, 10U);
    test_fill_payload(payload_b, sizeof(payload_b), 2U, 11U);
    len_a = make_request(stream, CZAR_VERSION, CZAR_TYPE_REQUEST,
                        1U, 10U, 100U, sizeof(payload_a), payload_a);
    len_b = make_request(stream + len_a, CZAR_VERSION, CZAR_TYPE_REQUEST,
                        2U, 11U, 200U, sizeof(payload_b), payload_b);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, stream, len_a + len_b, capture_frame, &capture);

    assert(capture.count == 2U);
    assert(capture.last.session_id == 2U);
    assert(capture.last.sequence == 11U);
}

static void test_crc_error_then_valid_frame(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[4];
    uint8_t bad[64];
    uint8_t good[64];
    size_t bad_len;
    size_t good_len;

    test_fill_payload(payload, sizeof(payload), 9U, 12U);
    bad_len = make_request(bad, CZAR_VERSION, CZAR_TYPE_REQUEST,
                           9U, 12U, 1U, sizeof(payload), payload);
    bad[bad_len - 1U] ^= 0x80U;
    test_fill_payload(payload, sizeof(payload), 9U, 13U);
    good_len = make_request(good, CZAR_VERSION, CZAR_TYPE_REQUEST,
                            9U, 13U, 2U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, bad, bad_len, capture_frame, &capture);
    CzarParser_Feed(&parser, good, good_len, capture_frame, &capture);

    assert(capture.count == 2U);
    assert(capture.last.status == CZAR_STATUS_OK);
    assert(parser.crc_error_count == 1U);
}

static void test_zero_length_and_unknown_type(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t frame[64];
    static const uint8_t one_byte_payload[] = { 0xAAU };
    size_t frame_len;

    CzarParser_Init(&parser);

    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             3U, 4U, 5U, 0U, NULL);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);
    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_LENGTH_ERROR);

    frame_len = make_request(frame, CZAR_VERSION, 0x7FU,
                             3U, 5U, 6U, 1U, one_byte_payload);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);
    assert(capture.count == 2U);
    assert(capture.last.status == CZAR_STATUS_UNSUPPORTED_TYPE);
}

static void test_unsupported_version_is_silent(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[3];
    uint8_t frame[64];
    size_t frame_len;

    test_fill_payload(payload, sizeof(payload), 8U, 2U);
    frame_len = make_request(frame, 0x02U, CZAR_TYPE_REQUEST,
                             8U, 2U, 3U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);

    assert(capture.count == 0U);
    assert(parser.unsupported_version_count == 1U);
}

static void test_magic_inside_payload_is_data(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[32];
    uint8_t frame[96];
    size_t frame_len;

    test_fill_payload(payload, sizeof(payload), 10U, 1U);
    payload[8] = 0x43U;
    payload[9] = 0x5AU;
    payload[10] = 0x41U;
    payload[11] = 0x52U;

    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             10U, 1U, 4U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);

    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
    assert(memcmp(capture.payload_copy, payload, sizeof(payload)) == 0);
}

static void test_arbitrary_non_pattern_payload_is_transport_data(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    static const uint8_t payload[] = {
        0x00U, 0xFFU, 0x01U, 0x02U, 0x7FU, 0x80U, 0x43U, 0x5AU
    };
    uint8_t frame[64];
    size_t frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                                    0x1234U, 0x5678U, 0x0102030405060708ULL,
                                    (uint16_t)sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);

    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
    assert(capture.last.payload_len == sizeof(payload));
    assert(memcmp(capture.payload_copy, payload, sizeof(payload)) == 0);
}

static void test_maximum_payload_frame(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[CZAR_MAX_PAYLOAD_SIZE];
    uint8_t frame[CZAR_REQUEST_MAX_FRAME_SIZE];
    size_t frame_len;

    test_fill_payload(payload, CZAR_MAX_PAYLOAD_SIZE, 0xAABBCCDDUL, 0x10203040UL);
    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             0xAABBCCDDUL, 0x10203040UL,
                             0x8877665544332211ULL,
                             CZAR_MAX_PAYLOAD_SIZE, payload);

    assert(frame_len == CZAR_REQUEST_MAX_FRAME_SIZE);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);

    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
    assert(capture.last.payload_len == CZAR_MAX_PAYLOAD_SIZE);
    assert(memcmp(capture.payload_copy, payload, CZAR_MAX_PAYLOAD_SIZE) == 0);
}

static void test_invalid_length_resynchronizes(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t stream[128];
    uint8_t payload[6];
    size_t valid_len;
    size_t prefix_len = CZAR_REQUEST_HEADER_SIZE;

    (void)memset(stream, 0x55, sizeof(stream));
    stream[0] = 0x43U;
    stream[1] = 0x5AU;
    stream[2] = 0x41U;
    stream[3] = 0x52U;
    stream[4] = CZAR_VERSION;
    stream[5] = CZAR_TYPE_REQUEST;
    stream[14] = 0x01U;
    stream[15] = 0x08U; /* 2049 bytes: reject immediately. */

    test_fill_payload(payload, sizeof(payload), 17U, 3U);
    valid_len = make_request(stream + prefix_len, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             17U, 3U, 9U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, stream, prefix_len + valid_len,
                    capture_frame, &capture);

    assert(parser.malformed_length_count == 1U);
    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
}

static void test_magic_split_across_chunks(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[8];
    uint8_t frame[64];
    static const uint8_t prefix[] = { 0x99U, 0x00U, 0x43U, 0x5AU, 0x41U };
    size_t frame_len;

    test_fill_payload(payload, sizeof(payload), 33U, 6U);
    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             33U, 6U, 10U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, prefix, sizeof(prefix), capture_frame, &capture);
    CzarParser_Feed(&parser, frame + 3U, frame_len - 3U,
                    capture_frame, &capture);

    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
}

static void test_discontinuity_drops_partial_frame(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    uint8_t payload[16];
    uint8_t frame[80];
    size_t frame_len;

    test_fill_payload(payload, sizeof(payload), 44U, 7U);
    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             44U, 7U, 11U, sizeof(payload), payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, 10U, capture_frame, &capture);
    assert(parser.length == 10U);

    CzarParser_NotifyDiscontinuity(&parser);
    assert(parser.length == 0U);
    assert(parser.discontinuity_count == 1U);

    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);
    assert(capture.count == 1U);
    assert(capture.last.status == CZAR_STATUS_OK);
}

static void test_response_payload_is_independent_of_request(void)
{
    CzarRequest request;
    static const uint8_t request_payload[] = {0x10U, 0x20U, 0x30U, 0x40U};
    static const uint8_t response_payload[] = {0xA1U, 0xB2U, 0xC3U};
    uint8_t response[CZAR_RESPONSE_MAX_FRAME_SIZE];
    size_t response_len;
    uint32_t expected_crc;
    uint32_t actual_crc;

    (void)memset(&request, 0, sizeof(request));
    request.version = CZAR_VERSION;
    request.type = CZAR_TYPE_REQUEST;
    request.session_id = 0x11223344UL;
    request.sequence = 0x55667788UL;
    request.payload_len = (uint16_t)sizeof(request_payload);
    request.payload = request_payload;
    request.status = CZAR_STATUS_OK;

    response_len = Czar_BuildResponse(response, sizeof(response), &request,
                                      100U, 250U,
                                      response_payload, (uint16_t)sizeof(response_payload));
    assert(response_len == CZAR_RESPONSE_HEADER_SIZE +
                           sizeof(response_payload) + CZAR_CRC_SIZE);
    assert(response[14] == sizeof(response_payload));
    assert(response[15] == 0U);
    assert(memcmp(response + CZAR_RESPONSE_HEADER_SIZE,
                  response_payload, sizeof(response_payload)) == 0);

    expected_crc = Czar_Crc32(response + 4U,
                              (size_t)(21U + sizeof(response_payload)));
    actual_crc = (uint32_t)response[response_len - 4U] |
                 ((uint32_t)response[response_len - 3U] << 8) |
                 ((uint32_t)response[response_len - 2U] << 16) |
                 ((uint32_t)response[response_len - 1U] << 24);
    assert(actual_crc == expected_crc);
}

static void test_response_serialization(void)
{
    CzarRequest request;
    uint8_t payload[4];
    uint8_t response[CZAR_RESPONSE_MAX_FRAME_SIZE];
    size_t response_len;
    uint32_t expected_crc;
    uint32_t actual_crc;

    test_fill_payload(payload, sizeof(payload), 0x11223344UL, 0x01020304UL);
    (void)memset(&request, 0, sizeof(request));
    request.version = CZAR_VERSION;
    request.type = CZAR_TYPE_REQUEST;
    request.session_id = 0x11223344UL;
    request.sequence = 0x01020304UL;
    request.payload_len = sizeof(payload);
    request.payload = payload;
    request.status = CZAR_STATUS_OK;

    response_len = Czar_BuildResponse(response, sizeof(response), &request,
                                      0xA1B2C3D4UL, 0x10203040UL,
                                      payload, sizeof(payload));
    assert(response_len == CZAR_RESPONSE_HEADER_SIZE + sizeof(payload) + CZAR_CRC_SIZE);
    assert(memcmp(response, "CZAR", 4U) == 0);
    assert(response[4] == CZAR_VERSION);
    assert(response[5] == CZAR_TYPE_RESPONSE);
    assert(response[14] == sizeof(payload));
    assert(response[15] == 0U);
    assert(response[16] == 0xD4U && response[17] == 0xC3U &&
           response[18] == 0xB2U && response[19] == 0xA1U);
    assert(response[20] == 0x40U && response[21] == 0x30U &&
           response[22] == 0x20U && response[23] == 0x10U);
    assert(response[24] == CZAR_STATUS_OK);
    assert(memcmp(response + CZAR_RESPONSE_HEADER_SIZE, payload, sizeof(payload)) == 0);

    expected_crc = Czar_Crc32(response + 4U, 21U + sizeof(payload));
    actual_crc = (uint32_t)response[29] |
                 ((uint32_t)response[30] << 8) |
                 ((uint32_t)response[31] << 16) |
                 ((uint32_t)response[32] << 24);
    assert(actual_crc == expected_crc);

    request.status = CZAR_STATUS_CRC_ERROR;
    response_len = Czar_BuildResponse(response, sizeof(response), &request, 1U, 2U,
                                      NULL, 0U);
    assert(response_len == CZAR_RESPONSE_HEADER_SIZE + CZAR_CRC_SIZE);
    assert(response[14] == 0U && response[15] == 0U);
    assert(response[24] == CZAR_STATUS_CRC_ERROR);
}

static void test_response_ack_control_payload_is_a_valid_request(void)
{
    CzarParser parser;
    TestCapture capture = {0};
    static const uint8_t ack_payload[4] = {0xFFU, 0x41U, 0x43U, 0x4BU};
    uint8_t frame[64];
    size_t frame_len;

    frame_len = make_request(frame, CZAR_VERSION, CZAR_TYPE_REQUEST,
                             0x11223344UL, 0x55667788UL,
                             0x0102030405060708ULL,
                             (uint16_t)sizeof(ack_payload), ack_payload);

    CzarParser_Init(&parser);
    CzarParser_Feed(&parser, frame, frame_len, capture_frame, &capture);

    assert(capture.count == 1U);
    assert(capture.last.type == CZAR_TYPE_REQUEST);
    assert(capture.last.session_id == 0x11223344UL);
    assert(capture.last.sequence == 0x55667788UL);
    assert(capture.last.payload_len == sizeof(ack_payload));
    assert(memcmp(capture.payload_copy, ack_payload, sizeof(ack_payload)) == 0);
}

int main(void)
{
    test_crc_vector();
    test_shared_golden_wire_vectors();
    test_payload_pattern();
    test_fragmented_frame();
    test_concatenated_frames();
    test_crc_error_then_valid_frame();
    test_zero_length_and_unknown_type();
    test_unsupported_version_is_silent();
    test_magic_inside_payload_is_data();
    test_arbitrary_non_pattern_payload_is_transport_data();
    test_maximum_payload_frame();
    test_invalid_length_resynchronizes();
    test_magic_split_across_chunks();
    test_discontinuity_drops_partial_frame();
    test_response_payload_is_independent_of_request();
    test_response_serialization();
    test_response_ack_control_payload_is_a_valid_request();

    (void)puts("CZAR V1 protocol tests: PASS");
    return 0;
}
