#include "czar_protocol.h"

#include <string.h>

static const uint8_t czar_magic[CZAR_MAGIC_SIZE] = { 0x43U, 0x5AU, 0x41U, 0x52U };

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p)
{
    return ((uint64_t)read_le32(p)) | ((uint64_t)read_le32(p + 4U) << 32);
}

static void write_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

uint32_t Czar_Crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    size_t i;
    uint8_t bit;

    if ((data == NULL) && (length != 0U))
    {
        return 0U;
    }

    for (i = 0U; i < length; i++)
    {
        crc ^= (uint32_t)data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 1U) != 0U)
            {
                crc = (crc >> 1) ^ 0xEDB88320UL;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFUL;
}

void CzarParser_Init(CzarParser *parser)
{
    if (parser != NULL)
    {
        (void)memset(parser, 0, sizeof(*parser));
    }
}

void CzarParser_Reset(CzarParser *parser)
{
    if (parser != NULL)
    {
        parser->length = 0U;
    }
}

void CzarParser_NotifyDiscontinuity(CzarParser *parser)
{
    if (parser != NULL)
    {
        parser->discarded_bytes += parser->length;
        parser->length = 0U;
        parser->discontinuity_count++;
    }
}

static void parser_consume(CzarParser *parser, uint16_t count)
{
    if (count >= parser->length)
    {
        parser->length = 0U;
        return;
    }

    (void)memmove(parser->buffer,
                  parser->buffer + count,
                  (size_t)(parser->length - count));
    parser->length = (uint16_t)(parser->length - count);
}

static uint16_t find_magic(const uint8_t *buffer, uint16_t length)
{
    uint16_t i;

    if (length < CZAR_MAGIC_SIZE)
    {
        return 0xFFFFU;
    }

    for (i = 0U; i <= (uint16_t)(length - CZAR_MAGIC_SIZE); i++)
    {
        if (memcmp(buffer + i, czar_magic, CZAR_MAGIC_SIZE) == 0)
        {
            return i;
        }
    }

    return 0xFFFFU;
}

static void parser_process(CzarParser *parser,
                           CzarFrameHandler handler,
                           void *context)
{
    for (;;)
    {
        uint16_t magic_offset;
        uint16_t payload_len;
        uint16_t frame_len;
        uint32_t received_crc;
        uint32_t calculated_crc;
        CzarRequest request;

        magic_offset = find_magic(parser->buffer, parser->length);
        if (magic_offset == 0xFFFFU)
        {
            uint16_t keep = 0U;
            uint16_t candidate;

            /* Preserve only a suffix that may be the beginning of MAGIC. */
            for (candidate = 1U; candidate <= 3U; candidate++)
            {
                if ((parser->length >= candidate) &&
                    (memcmp(parser->buffer + parser->length - candidate,
                            czar_magic,
                            candidate) == 0))
                {
                    keep = candidate;
                }
            }

            if (parser->length > keep)
            {
                const uint16_t discard = (uint16_t)(parser->length - keep);
                parser->discarded_bytes += discard;
                parser_consume(parser, discard);
            }
            return;
        }

        if (magic_offset > 0U)
        {
            parser->discarded_bytes += magic_offset;
            parser_consume(parser, magic_offset);
        }

        if (parser->length < CZAR_REQUEST_HEADER_SIZE)
        {
            return;
        }

        payload_len = read_le16(parser->buffer + 14U);
        if (payload_len > CZAR_MAX_PAYLOAD_SIZE)
        {
            parser->malformed_length_count++;
            parser->discarded_bytes++;
            parser_consume(parser, 1U);
            continue;
        }

        frame_len = (uint16_t)(CZAR_REQUEST_HEADER_SIZE +
                               payload_len +
                               CZAR_CRC_SIZE);
        if (parser->length < frame_len)
        {
            return;
        }

        received_crc = read_le32(parser->buffer +
                                 CZAR_REQUEST_HEADER_SIZE + payload_len);
        calculated_crc = Czar_Crc32(parser->buffer + 4U,
                                    (size_t)(20U + payload_len));

        request.version = parser->buffer[4U];
        request.type = parser->buffer[5U];
        request.session_id = read_le32(parser->buffer + 6U);
        request.sequence = read_le32(parser->buffer + 10U);
        request.payload_len = payload_len;
        request.android_tx_ns = read_le64(parser->buffer + 16U);
        request.payload = NULL;
        request.status = CZAR_STATUS_OK;

        if (received_crc != calculated_crc)
        {
            parser->crc_error_count++;
            request.status = CZAR_STATUS_CRC_ERROR;
            request.payload_len = 0U;
        }
        else if (request.version != CZAR_VERSION)
        {
            parser->unsupported_version_count++;
            parser_consume(parser, frame_len);
            continue;
        }
        else
        {
            request.payload = (payload_len > 0U) ?
                              (parser->buffer + CZAR_REQUEST_HEADER_SIZE) : NULL;

            if (request.type != CZAR_TYPE_REQUEST)
            {
                request.status = CZAR_STATUS_UNSUPPORTED_TYPE;
            }
            else if (payload_len == 0U)
            {
                request.status = CZAR_STATUS_LENGTH_ERROR;
            }
        }

        parser->dispatched_frame_count++;
        if (handler != NULL)
        {
            handler(context, &request);
        }

        /*
         * Consume the declared candidate as one frame. MAGIC bytes inside its
         * payload are data, not a resynchronization point.
         */
        parser_consume(parser, frame_len);
    }
}

void CzarParser_Feed(CzarParser *parser,
                     const uint8_t *data,
                     size_t length,
                     CzarFrameHandler handler,
                     void *context)
{
    size_t i;

    if ((parser == NULL) || ((data == NULL) && (length != 0U)))
    {
        return;
    }

    for (i = 0U; i < length; i++)
    {
        /*
         * A complete max-size candidate is processed as soon as its final
         * byte arrives. This guard is defensive against corrupted state.
         */
        if (parser->length >= CZAR_REQUEST_MAX_FRAME_SIZE)
        {
            parser->discarded_bytes++;
            parser_consume(parser, 1U);
        }

        parser->buffer[parser->length] = data[i];
        parser->length++;
        parser_process(parser, handler, context);
    }
}

size_t Czar_BuildResponse(uint8_t *destination,
                          size_t destination_capacity,
                          const CzarRequest *request,
                          uint32_t stm32_rx_us,
                          uint32_t stm32_tx_us,
                          const uint8_t *response_payload,
                          uint16_t response_payload_len)
{
    uint16_t payload_len = response_payload_len;
    size_t frame_len;
    uint32_t crc;

    if ((destination == NULL) || (request == NULL))
    {
        return 0U;
    }

    if (request->status > CZAR_STATUS_CRC_ERROR)
    {
        return 0U;
    }

    if ((payload_len > CZAR_MAX_PAYLOAD_SIZE) ||
        ((payload_len > 0U) && (response_payload == NULL)))
    {
        return 0U;
    }

    if (((request->status == CZAR_STATUS_CRC_ERROR) ||
         (request->status == CZAR_STATUS_LENGTH_ERROR)) &&
        (payload_len != 0U))
    {
        return 0U;
    }

    frame_len = (size_t)CZAR_RESPONSE_HEADER_SIZE +
                (size_t)payload_len +
                (size_t)CZAR_CRC_SIZE;
    if (destination_capacity < frame_len)
    {
        return 0U;
    }

    destination[0U] = czar_magic[0U];
    destination[1U] = czar_magic[1U];
    destination[2U] = czar_magic[2U];
    destination[3U] = czar_magic[3U];
    destination[4U] = CZAR_VERSION;
    destination[5U] = CZAR_TYPE_RESPONSE;
    write_le32(destination + 6U, request->session_id);
    write_le32(destination + 10U, request->sequence);
    write_le16(destination + 14U, payload_len);
    write_le32(destination + 16U, stm32_rx_us);
    write_le32(destination + 20U, stm32_tx_us);
    destination[24U] = request->status;

    if (payload_len > 0U)
    {
        (void)memcpy(destination + CZAR_RESPONSE_HEADER_SIZE,
                     response_payload,
                     payload_len);
    }

    crc = Czar_Crc32(destination + 4U, (size_t)(21U + payload_len));
    write_le32(destination + CZAR_RESPONSE_HEADER_SIZE + payload_len, crc);

    return frame_len;
}
