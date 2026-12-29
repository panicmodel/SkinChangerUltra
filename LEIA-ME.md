# ULTRA - fontes e materiais do projeto

Nota da build atual: `SkinChangerRebuild/cliente-keyauth/SkinChangerCompleto.exe` usa a tela original e KeyAuth API 1.3 para a aplicacao SkinChangerUltra. O arquivo keyauth-login.dat e separado das chaves antigas. O perfil da ponte foi validado na coleta da build com timestamp 0x6B214E44; a aplicacao visual em partida ainda precisa de teste.

Pacote organizado a partir da pasta original encontrada na Lixeira e dos materiais usados neste projeto. Os arquivos da Lixeira foram preservados.

## Estrutura

- SkinChangerRebuild/src: codigo C++ do menu, licenciamento e ponte.
- SkinChangerRebuild/runtime_overrides: scripts Python editaveis do coletor, importador e aparencias.
- SkinChangerRebuild/backend: scripts ativos e runtime fornecido da ponte.
- SkinChangerRebuild/third_party: ImGui, biblioteca JSON e SDK de autenticacao.
- SkinChangerRebuild/assets: logo, fontes, icones e banco de imagens.
- SkinChangerRebuild/data: catalogo atualizado, vinculos, lista das novidades e relatorios.
- SkinChangerRebuild/build: EXE compilado e DLL de autenticacao.
- _tools: ferramentas originais de preparacao, extracao e verificacao.
- Testes: testes adicionais de catalogo, persistencia e licenciamento.
- Coletas: tabelas de cosmeticos coletadas do jogo nesta atualizacao.
- RecursosExtraidos e _unpacked: recursos e materiais extraidos dos executaveis fornecidos.
- Referencias: executaveis de origem e materiais de inspecao disponiveis.
- SDKs: ZIP do SDK e instalador fornecidos.
- Documentacao/Menu.md: instrucoes de uso e limitacoes conhecidas.

## Compilar e executar

Use o Visual Studio 2022 com as ferramentas C++ x64 e o Windows SDK. Abra SkinChangerRebuild e execute build.bat. Se o Visual Studio estiver em outra pasta, ajuste VSDIR nesse arquivo. As dependencias do projeto estao incluidas. O SDK recebido exige o runtime Microsoft Visual C++ x64.

O programa compilado fica em SkinChangerRebuild/build/SkinChangerVisual.exe, junto de OliviaAuth.dll. Os recursos sao carregados da pasta SkinChangerRebuild. O EXE muda de nome ao iniciar; nas proximas aberturas, execute o arquivo com o nome novo. A autenticacao continua usando o SDK fornecido e a versao 1.0.0.

## Atualizacao de skins

A coleta incluida adicionou 211 registros, com 191 de armas, 9 de armas brancas e 11 de herois. As 40 combinacoes solicitadas foram encontradas e vinculadas. O menu inclui Atualizar catalogo de skins e o filtro Mostrar somente novidades. Faltam miniaturas para 207 registros novos, e a aparencia de cada nova skin em partida ainda precisa de verificacao.

## Testes

Os testes Python em Testes usam caminhos relativos a este pacote. Execute-os com Python 3.12 no Windows. Os testes C++ em _tools e Testes/Licenca precisam das ferramentas C++ x64. Os cenarios simulados executam fora do jogo. Os probes de runtime inicializam o SDK real e precisam receber a pasta que contem OliviaAuth.dll.

Algumas ferramentas historicas em _tools e os materiais de referencia preservam caminhos absolutos do ambiente original. Confira seus caminhos antes de utiliza-las. A compilacao do menu usa os arquivos relativos a SkinChangerRebuild.

## Abrangencia dos fontes

O pacote inclui todos os fontes e materiais disponiveis do projeto. O menu C++ e os scripts modificados estao editaveis. A ponte e o SDK recebidos tambem possuem componentes binarios cujos codigos-fonte originais nao foram fornecidos. Os materiais extraidos e decodificados disponiveis estao em Referencias para consulta.

Foram omitidos historicos de uso, favoritos pessoais, caches, backups de importacoes anteriores e arquivos intermediarios de compilacao. A coleta atual e os executaveis de referencia foram incluidos.

MANIFESTO_SHA256.csv registra o tamanho e o SHA-256 dos arquivos entregues. COPIAS_VERIFICADAS.json registra a verificacao das copias recuperadas.
