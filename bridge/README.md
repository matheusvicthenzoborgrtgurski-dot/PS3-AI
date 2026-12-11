# PS3-AI Bridge (OpenRouter)

A bridge HTTP em Python executada no Android/Termux ou em um computador. O PS3 conversa somente com a bridge; a chave da API nunca vai para o PKG.

## Configuração

Variáveis de ambiente no dispositivo que executa a bridge:

- `OPENROUTER_API_KEY`: chave privada da OpenRouter.
- `OPENROUTER_MODEL`: modelo principal; padrão `openrouter/free`.
- `PS3AI_BRIDGE_TOKEN`: token compartilhado entre PS3 e bridge (recomendado).
- `PS3AI_BRIDGE_HOST`: padrão `0.0.0.0`.
- `PS3AI_BRIDGE_PORT`: padrão `8765`.
- `PS3AI_WEB_SEARCH`: use `0` para desativar pesquisa web; padrão ativado.

Nunca envie a chave ou o token em mensagens, nem os inclua no repositório. Não exponha a porta da bridge diretamente à internet.

## Inicialização

Atualmente a versão base usa apenas a biblioteca padrão do Python:

```sh
python3 server.py
```

O PS3 e o celular/computador precisam estar na mesma rede local.

## Endpoints

- `GET /health`
- `POST /chat`

O corpo de `/chat` contém uma lista `messages` com mensagens `user` e `assistant`, em ordem cronológica. A última mensagem deve ser do usuário. Se `PS3AI_BRIDGE_TOKEN` estiver definido, o cliente envia o cabeçalho `X-PS3AI-Token`.

Resposta de sucesso: `{"ok":true,"reply":"...","model":"..."}`.

## Recursos nativos da bridge

A própria bridge decide quando pesquisar informações atuais. Para temas de PS3, consulta fontes públicas de homebrew; também pode pesquisar repositórios públicos do GitHub. Esses recursos são internos da IA/API e não aparecem como plugins instaláveis na interface.

Metadados de fontes consultadas podem ser guardados em `knowledge.json` para recuperação posterior. A base armazena títulos, URLs e pequenos trechos, não baixa nem executa programas.

## Próxima etapa: SDK, fallback e JSON estruturado

A migração para o SDK oficial `openai` com `base_url` da OpenRouter será feita separadamente, depois de validar a limpeza da interface. Nessa etapa:

1. O roteador `openrouter/free` será a primeira opção.
2. Uma lista configurável de modelos alternativos será usada quando a primeira tentativa falhar.
3. A bridge tentará solicitar uma resposta JSON com o campo `reply`.
4. Se um modelo não aceitar saída estruturada, a bridge terá uma tentativa de compatibilidade e validará o conteúdo antes de responder ao PS3.

O SDK e os fallbacks ainda não estão ativados nesta revisão.
