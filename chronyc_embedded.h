#ifndef GOT_CHRONYC_EMBEDDED_H
#define GOT_CHRONYC_EMBEDDED_H

char *chronyc_run_embedded(const char *hostnames, int port, int csv_mode,
                           const char *command);

#endif