# PS3-AI

Assistente homebrew nativa para PlayStation 3, com interface retrô inspirada na XMB.

## Arquitetura atual

- Aplicativo PS3 em C/PSL1GHT: interface RSX, DualShock 3, teclado USB, mouse e conversa.
- Bridge Android/PC em Python: conecta o PS3 à API OpenRouter e mantém a chave fora do PKG.
- Modo offline: mensagens locais básicas quando a rede não está disponível.
- Pesquisa na web e consulta a repositórios públicos são recursos internos da bridge, acionados conforme a pergunta; não são plugins instaláveis.

## Controles

| Controle | Ação |
|---|---|
| Direcional ↑ / ↓ | Rolar conversa |
| X | Enviar mensagem |
| O | Sair |
| L1 / R1 | Rolar conversa por página |
| Teclado USB | Digitar e enviar |
| Mouse USB | Cursor e botão Enviar |

## Bridge OpenRouter

A bridge fica em `bridge/server.py`. Consulte `bridge/README.md` para configurar:

- `OPENROUTER_API_KEY`: chave privada, somente no celular/PC.
- `OPENROUTER_MODEL`: modelo padrão (atualmente `openrouter/free`).
- `PS3AI_BRIDGE_TOKEN`: token compartilhado entre PS3 e bridge.
- `PS3AI_BRIDGE_HOST` e `PS3AI_BRIDGE_PORT`: endereço local do servidor.

Endpoints usados pelo PS3:

- `GET /health`
- `POST /chat`

Nunca coloque a chave real no repositório ou no PKG. Não exponha a porta da bridge diretamente à internet.

## Próximas melhorias da IA

1. Migrar a chamada HTTP manual para o SDK oficial `openai`, apontado para a URL compatível da OpenRouter.
2. Adicionar tentativas alternativas de modelos gratuitos com limites e tratamento de erros.
3. Solicitar saída JSON estruturada quando o modelo suportar e validar a resposta antes de entregar ao PS3.
4. Manter fallback de texto simples caso um modelo gratuito não aceite saída estruturada.
5. Testar a bridge no Android antes de reconstruir o PKG.

A Alpha é um homebrew comum iniciado pela XMB, não um plugin residente.
