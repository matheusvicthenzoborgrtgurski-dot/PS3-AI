# Configuracao do cliente nativo

O cliente do PS3 conversa com a ponte Android por HTTP na rede Wi-Fi local.

## Configuracao local do PS3

O cliente procura este arquivo:

`/dev_hdd0/game/PS3AI0001/USRDIR/ps3ai.cfg`

O arquivo deve conter somente o valor de `PS3AI_BRIDGE_TOKEN` que foi definido localmente no `iniciar.py` do Termux, em uma unica linha:

```text
COLE_AQUI_O_MESMO_TOKEN_DO_TERMUX
```

Substitua o texto de exemplo pelo token real **diretamente no arquivo do PS3**. Nao envie o token em mensagens, nao o coloque no GitHub e nao inclua o arquivo em commits ou no PKG.

## Rede

O destino inicial desta compilacao e o celular na rede local:

- Host: `192.168.1.102`
- Porta: `8765`
- Endpoint: `POST /chat`

O celular e o PS3 precisam estar na mesma rede Wi-Fi. O Termux precisa continuar com `python iniciar.py` em execucao.

## Observacoes

- A chave OpenRouter permanece somente no Termux.
- O cliente envia a mensagem do usuario e recebe a resposta da IA.
- A requisicao ocorre em uma thread PPU separada para nao bloquear o desenho do chat.
- Esta etapa ainda nao cria o PKG final; o workflow atual compila o ELF/SELF. O empacotamento e a instalacao serao tratados depois da validacao da compilacao.
