# PS3-AI

Assistente homebrew nativa para PlayStation 3, com interface retrô inspirada na XMB.

## Objetivo

Criar uma assistente controlada pelo DualShock 3, com comandos locais para o console e integração opcional com uma IA externa por meio de uma ponte de rede.

## Plataforma inicial

- Console de testes: PS3 Super Slim com HEN 4.93.
- Aplicativo nativo em C, com PSL1GHT.
- Interface 720p/1080p, navegação pelo controle.
- Visual retrô: azul, preto, ondas e ícones inspirados na identidade visual do PS3.

## Alpha 0.1 — Fundação

A primeira versão será um homebrew comum iniciado pela XMB. Ela terá:

- Tela inicial e menu navegável pelo DualShock 3.
- Tela de conversa demonstrativa (sem depender da internet).
- Estrutura modular para comandos, áudio e rede.
- Saída segura para a XMB.
- Workflow de compilação e empacotamento PKG, após validar o ambiente e as APIs disponíveis.

## Controles planejados

| Controle | Ação |
|---|---|
| Direcional ↑ / ↓ | Navegar |
| X | Confirmar |
| O | Voltar |
| START | Configurações |
| SELECT | Limpar conversa |
| L1 / R1 | Trocar seção |

## Arquitetura planejada

- Aplicativo PS3: interface, controle, comandos locais e áudio.
- Ponte externa (Python): comunicação com o serviço de IA, sem tentar executar um modelo grande no PS3.
- Modo offline: comandos e respostas básicas locais quando a rede não estiver disponível.

## Segurança

Ações que alteram o estado do console, como desligar ou reiniciar, deverão pedir confirmação antes da execução.

## Recursos adicionados na base Alpha

- Menu principal com seis áreas.
- Máquina de estados para navegação pelo controle.
- Respostas locais iniciais em português (módulo de assistente offline).
- Catálogo de comandos com confirmação visual modelada.
- Ações de desligar/reiniciar ainda não são executadas nesta etapa; a confirmação é apenas uma etapa de interface.
- Áreas de música, sistema e configurações reservadas para implementação.

## Próximas etapas

1. Validar toolchain, bibliotecas e APIs reais do PSL1GHT.
2. Criar a base compilável e a primeira tela.
3. Adicionar navegação pelo controle.
4. Gerar e testar o primeiro PKG no console.
5. Só depois avançar para comandos, áudio e integração com IA.

A integração profunda com a XMB e a saudação durante a inicialização ficam para uma fase posterior. A Alpha 0.1 não será um plugin residente.
