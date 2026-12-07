#ifndef PS3AI_BRIDGE_CLIENT_H
#define PS3AI_BRIDGE_CLIENT_H

#include <stddef.h>

int bridge_client_init(void);
int bridge_client_request(const char *message);
/* Returns 1 when a request finishes, 0 while idle/running. */
int bridge_client_poll(char *reply, size_t reply_size);
int bridge_client_plugins(int enabled[3]);
int bridge_client_plugin_toggle(int index, int enabled, int states[3]);
void bridge_client_shutdown(void);

#endif
