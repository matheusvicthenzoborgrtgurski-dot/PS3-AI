# Empacotamento e instalacao do PKG

O workflow de GitHub Actions gera o aplicativo nativo e o pacote de instalacao.

## Artefato

Baixe o artefato `PS3-AI-alpha-0.1-build` na execucao verde do GitHub Actions. Ele deve conter:

- `PS3-AI.elf`: executavel ELF de depuracao/construcao.
- `PS3-AI.self`: SELF de saida da compilacao.
- `PS3-AI.pkg`: pacote de instalacao para PS3.

Somente o `.pkg` e instalado pela XMB. Nao renomeie ELF/SELF para PKG.

## Seguranca da ponte

O pacote nao inclui `ps3ai.cfg`, a chave OpenRouter nem o token da ponte. O arquivo de configuracao deve ser criado localmente no console, em:

`/dev_hdd0/game/PS3AI0001/USRDIR/ps3ai.cfg`

Ele deve conter somente o token local da ponte, em uma linha. Nunca envie esse valor para o GitHub ou para mensagens.

## Instalacao

1. Copie `PS3-AI.pkg` para a raiz de um dispositivo USB em FAT32.
2. Conecte o USB ao PS3 com HEN habilitado.
3. Na coluna Jogo, abra Gerenciador de pacotes > Instalar arquivos PKG > Diretorio padrao.
4. Selecione PS3-AI e aguarde a instalacao.
5. Para a comunicacao com a IA, mantenha o servidor Termux ativo no celular e configure o arquivo local `ps3ai.cfg`.

A primeira geracao do PKG deve ser validada pelo GitHub Actions antes de qualquer teste no console. A compilacao verde, sozinha, nao comprova que o aplicativo ja foi executado no hardware.
