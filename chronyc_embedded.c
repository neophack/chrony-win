#include "config.h"

#include "sysincl.h"

#include "candm.h"
#include "chronyc_embedded.h"

struct ChronycCaptureBuffer {
  char *data;
  size_t length;
  size_t capacity;
  int failed;
};

static struct ChronycCaptureBuffer *capture_buffer;

static int
ensure_capture_capacity(struct ChronycCaptureBuffer *buffer, size_t extra)
{
  char *new_data;
  size_t new_capacity, required;

  if (buffer->failed)
    return 0;

  required = buffer->length + extra + 1;
  if (required <= buffer->capacity)
    return 1;

  new_capacity = buffer->capacity ? buffer->capacity : 256;
  while (new_capacity < required)
    new_capacity *= 2;

  new_data = realloc(buffer->data, new_capacity);
  if (!new_data) {
    buffer->failed = 1;
    return 0;
  }

  buffer->data = new_data;
  buffer->capacity = new_capacity;

  return 1;
}

static int
append_capture_bytes(struct ChronycCaptureBuffer *buffer, const char *data, size_t length)
{
  if (!length)
    return 1;

  if (!ensure_capture_capacity(buffer, length))
    return 0;

  memcpy(buffer->data + buffer->length, data, length);
  buffer->length += length;
  buffer->data[buffer->length] = '\0';

  return 1;
}

static int
append_capture_vformat(struct ChronycCaptureBuffer *buffer, const char *format, va_list ap)
{
  va_list copy;
  int length;

  va_copy(copy, ap);
#ifdef _WIN32
  length = _vscprintf(format, copy);
#else
  length = vsnprintf(NULL, 0, format, copy);
#endif
  va_end(copy);

  if (length < 0) {
    buffer->failed = 1;
    return -1;
  }

  if (!ensure_capture_capacity(buffer, (size_t)length))
    return -1;

  va_copy(copy, ap);
  vsnprintf(buffer->data + buffer->length,
            buffer->capacity - buffer->length, format, copy);
  va_end(copy);

  buffer->length += (size_t)length;
  return length;
}

static int
chronyc_capture_printf(const char *format, ...)
{
  int ret;
  va_list ap;

  va_start(ap, format);
  ret = append_capture_vformat(capture_buffer, format, ap);
  va_end(ap);

  return ret;
}

static int
chronyc_capture_vfprintf(FILE *stream, const char *format, va_list ap)
{
  (void)stream;
  return append_capture_vformat(capture_buffer, format, ap);
}

static int
chronyc_capture_putc(int c, FILE *stream)
{
  char ch;

  (void)stream;

  ch = (char)c;
  return append_capture_bytes(capture_buffer, &ch, 1) ? (unsigned char)ch : EOF;
}

static int
chronyc_capture_fflush(FILE *stream)
{
  (void)stream;
  return 0;
}

static int
chronyc_capture_ferror(FILE *stream)
{
  (void)stream;
  return capture_buffer && capture_buffer->failed;
}

#define CHRONYC_PRINTF chronyc_capture_printf
#define CHRONYC_VFPRINTF chronyc_capture_vfprintf
#define CHRONYC_PUTC chronyc_capture_putc
#define CHRONYC_FFLUSH chronyc_capture_fflush
#define CHRONYC_FERROR chronyc_capture_ferror
#define main chronyc_embedded_main
#include "client.c"
#undef main
#undef CHRONYC_PRINTF
#undef CHRONYC_VFPRINTF
#undef CHRONYC_PUTC
#undef CHRONYC_FFLUSH
#undef CHRONYC_FERROR

static char *
empty_capture_output(void)
{
  char *output;

  output = malloc(1);
  if (output)
    output[0] = '\0';

  return output;
}

char *
chronyc_run_embedded(const char *hostnames, int port, int csv, const char *command)
{
  struct ChronycCaptureBuffer buffer;
  const char *server_list;
  char *line;
  char *output;

  if (!command)
    return NULL;

  memset(&buffer, 0, sizeof (buffer));
  capture_buffer = &buffer;

  quit = 0;
  on_terminal = 0;
  no_dns = 0;
  source_names = 0;
  csv_mode = !!csv;
  end_dot = 0;
  max_retries = 2;
  initial_timeout = 1000;
  proto_version = PROTO_VERSION_NUMBER;
  sock_fd = -1;
  server_addresses = NULL;

  server_list = hostnames && *hostnames ? hostnames : "127.0.0.1,::1";
  line = malloc(strlen(command) + 1);
  if (!line)
    goto cleanup;

  strcpy(line, command);

  DNS_SetAddressFamily(IPADDR_UNSPEC);

#ifdef _WIN32
  {
    WSADATA wsa_data;
    WSAStartup(MAKEWORD(2, 2), &wsa_data);
  }
#endif

  SCK_Initialise(IPADDR_UNSPEC);
  server_addresses = get_addresses(server_list, port > 0 ? port : DEFAULT_CANDM_PORT);

  if (!server_addresses || ARR_GetSize(server_addresses) == 0 || !open_io()) {
    chronyc_capture_printf("506 Cannot talk to daemon\n");
    free(line);
    line = NULL;
    goto cleanup;
  }

  process_line(line);
  free(line);
  line = NULL;

cleanup:
  if (line)
    free(line);

  close_io();

  if (server_addresses) {
    free_addresses(server_addresses);
    server_addresses = NULL;
  }

  SCK_Finalise();
  UTI_ResetGetRandomFunctions();
  capture_buffer = NULL;

  if (buffer.failed) {
    free(buffer.data);
    return NULL;
  }

  output = buffer.data;
  if (!output)
    output = empty_capture_output();

  return output;
}