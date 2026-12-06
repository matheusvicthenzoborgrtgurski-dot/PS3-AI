#include "commands.h"

const char *commands_name(ps3ai_command command)
{
    switch (command) {
        case PS3AI_CMD_SHUTDOWN: return "Desligar PS3";
        case PS3AI_CMD_RESTART: return "Reiniciar PS3";
        case PS3AI_CMD_SYSTEM_INFO: return "Informacoes do sistema";
        default: return "Comando desconhecido";
    }
}

const char *commands_description(ps3ai_command command)
{
    switch (command) {
        case PS3AI_CMD_SHUTDOWN: return "Solicita o desligamento do console.";
        case PS3AI_CMD_RESTART: return "Solicita a reinicializacao do console.";
        case PS3AI_CMD_SYSTEM_INFO: return "Mostra informacoes basicas do console.";
        default: return "Este comando ainda nao esta disponivel.";
    }
}

int commands_requires_confirmation(ps3ai_command command)
{
    return command == PS3AI_CMD_SHUTDOWN || command == PS3AI_CMD_RESTART;
}
