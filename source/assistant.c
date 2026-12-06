#include <string.h>
#include "assistant.h"

const char *assistant_name(void)
{
    return "PS3 AI";
}

const char *assistant_welcome(void)
{
    return "Ola! Sou o PS3 AI. Como posso ajudar?";
}

const char *assistant_reply(const char *message)
{
    if (!message || !message[0])
        return "Digite uma mensagem para conversarmos.";

    if (strstr(message, "ola") || strstr(message, "Ola") ||
        strstr(message, "oi") || strstr(message, "Oi"))
        return "Ola! Que bom falar com voce.";

    if (strstr(message, "ps3") || strstr(message, "PS3"))
        return "Posso ajudar com informacoes e funcoes do seu PlayStation 3.";

    if (strstr(message, "musica") || strstr(message, "Musica"))
        return "A area de musica esta sendo preparada.";

    if (strstr(message, "desligar") || strstr(message, "reiniciar"))
        return "Esses comandos exigirao confirmacao antes de qualquer acao.";

    if (strstr(message, "ajuda") || strstr(message, "Ajuda"))
        return "Use o direcional para navegar, X para selecionar e O para voltar.";

    return "Ainda estou aprendendo. A conexao com a IA online chegara em uma proxima etapa.";
}
