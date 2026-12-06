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

### Ponte externa
- Serviço Python executado fora do PS3.
- Recebe mensagens do cliente e encaminha para o serviço de IA configurado.
- Devolve respostas em formato simples, compatível com o cliente nativo.
- Não armazena chaves de API no console.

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
