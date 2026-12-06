#ifndef PS3AI_COMMANDS_H
#define PS3AI_COMMANDS_H

typedef enum {
    PS3AI_CMD_SHUTDOWN = 0,
    PS3AI_CMD_RESTART,
    PS3AI_CMD_SYSTEM_INFO,
    PS3AI_CMD_COUNT
} ps3ai_command;

const char *commands_name(ps3ai_command command);
const char *commands_description(ps3ai_command command);
int commands_requires_confirmation(ps3ai_command command);

#endif
