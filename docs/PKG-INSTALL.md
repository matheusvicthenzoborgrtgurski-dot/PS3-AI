# Empacotamento e instalacao do PKG

O workflow de GitHub Actions gera o aplicativo nativo e os pacotes de instalacao.

## Artefato

Baixe o artefato `PS3-AI` na execucao verde do GitHub Actions. Ele deve conter:

- `PS3-AI.pkg`: pacote final de instalacao para PS3.
- `PS3-AI-debug.pkg`: pacote de depuracao.

O arquivo `PS3-AI.CFG` e incluído automaticamente em `USRDIR/PS3-AI.CFG`, ao lado de `EBOOT.BIN`.

## Seguranca da ponte

O conteúdo do arquivo e fornecido ao workflow pelo GitHub Actions Secret `PS3AI_CFG_CONTENT`; ele nao fica gravado no codigo-fonte do repositorio. Como o token e empacotado dentro do PKG, qualquer pessoa que obtenha o pacote pode extraí-lo. Distribua o PKG apenas a quem deve ter acesso à ponte e troque o token se houver suspeita de exposição.

A chave OpenRouter continua somente na ponte Android; ela nao deve ser colocada no PKG.

## Instalacao

1. Copie `PS3-AI.pkg` para a raiz de um dispositivo USB em FAT32.
2. Conecte o USB ao PS3 com HEN habilitado.
3. Na coluna Jogo, abra Gerenciador de pacotes > Instalar arquivos PKG > Diretorio padrao.
4. Selecione PS3-AI e aguarde a instalacao.

A compilacao verde confirma a montagem e as verificacoes automatizadas do PKG, mas o teste final de inicializacao e comunicacao ainda deve ser feito no console.
