# Arquitetura — PS3-AI

## Princípio de desenvolvimento

Começar com um homebrew nativo simples e verificável. Não implementar integração residente com a XMB antes de existir uma aplicação estável, um processo de saída confiável e uma base de APIs confirmadas.

## Componentes

### Aplicativo PS3
- main: inicialização e ciclo principal.
- controller: leitura do DualShock 3.
- graphics e interface: desenho e telas.
- assistant: estado da conversa e respostas locais.
- commands: comandos permitidos do console, sempre com confirmação quando forem destrutivos.
- audio: reprodução e saída de voz, após validar bibliotecas disponíveis.
- network: comunicação com a ponte externa.

### Ponte externa — OpenRouter
- Implementação inicial em `bridge/server.py`, usando somente a biblioteca padrão do Python.
- O dispositivo da ponte faz HTTPS para `https://openrouter.ai/api/v1/chat/completions`.
- Modelo padrão configurado como `openrouter/free`; pode ser alterado por variável de ambiente.
- A chave é lida de `OPENROUTER_API_KEY` no dispositivo da ponte e nunca é enviada ao PS3.
- API local: `GET /health` e `POST /chat`; a conversa é enviada como uma lista de mensagens `user`/`assistant`.
- Token local opcional por `PS3AI_BRIDGE_TOKEN`; recomendado em qualquer rede compartilhada.
- A ponte deve ficar numa rede local confiável e não deve ser exposta diretamente à internet.

### Estado da integração
- Ponte Python: scaffold criado.
- Cliente HTTP nativo no PS3: ainda não implementado.
- Envio do histórico e retorno visual das respostas: ainda não implementados.

## Fluxo da Alpha 0.1

1. Inicializar vídeo e entrada do controle usando APIs confirmadas.
2. Mostrar tela inicial retrô.
3. Permitir navegar pelo menu.
4. Abrir uma conversa demonstrativa offline.
5. Encerrar o aplicativo de forma segura e retornar à XMB.

## Fora do escopo da Alpha 0.1

- Plugin SPRX residente na XMB.
- Execução automática no coldboot.
- Desligamento/reinicialização por comandos de voz.
- Modelo de IA executado localmente no PS3.

Esses itens dependem de pesquisa técnica e testes separados. Nenhuma API será presumida: cada chamada será conferida contra os headers e exemplos reais do PSL1GHT usado no build.
