# ULTRA - menu externo Blood Strike

Execute SkinChangerVisual.exe. INSERT e F7 mostram ou ocultam a janela. Segurar uma tecla nao provoca repeticao; apertar ambas juntas alterna uma unica vez.

Ao ocultar com INSERT ou F7, a janela nativa usa SW_HIDE e libera a captura do mouse. O menu oculto deixa de participar dos cliques no centro da tela; os atalhos continuam sendo verificados para reabrir a janela.

Interface ImGui 780 x 640 baseada na referencia fornecida, logo Design_sem_nome_1.png ampliada e destaque #ff0000. Fonte Nunito com suporte complementar aos caracteres dos nomes fornecidos, botoes maiores e icones inferiores ampliados. Lista com miniaturas a esquerda, duas colunas de skins a direita e oito categorias na barra inferior: Rifle, SMG, Sniper, Shotgun, Pistola, Brancas, Herois e Ceu. A janela e um processo externo, fica acima das outras janelas e pode ser arrastada pelo cabecalho.

Busca de skins por nome ou ID. A estrela de cada cartao adiciona/remove o favorito. Colecao + filtra os favoritos da categoria atual. Os favoritos sao preservados ao encerrar o aplicativo. O icone de aparencia alterna a opacidade. O botao _ minimiza; INSERT restaura o menu.

O pacote inclui 5.179 registros de skins de armas, 112 de facas/armas brancas, 644 camuflagens, 29 ceus e 474 registros carregados de herois/variantes. Foram adicionados 2.207 registros a partir dos catalogos fornecidos. Outras categorias foram excluidas do pacote e do menu. Isso cobre o material fornecido, sem afirmar cobertura de todo o catalogo atual do jogo.

Ha miniaturas de modelo/familia vinculadas por ID para 2.606 registros de armas/facas e 600 texturas base de camuflagem. Niveis e variantes podem compartilhar a mesma miniatura. Previa da familia, textura base e retrato do heroi sao identificados nos cartoes. Ha 20 retratos base de herois. Os cartoes de herois usam o retrato base identificado; isso nao comprova uma foto da variante. Ceus e outros itens sem vinculo exibem "Sem foto nos arquivos", acompanhados de um simbolo de categoria. O pacote nao contem uma foto individual para cada variante.

Facas e armas brancas ficam agrupadas por modelo, com busca e prioridade para grupos com imagens. A selecao distingue variantes que compartilham o mesmo ID. Camuflagens universais nao aparecem na aba de facas. A classificacao usa as tabelas de subtipo, preservando modelos explicitamente classificados como armas brancas.

## Ponte de aplicacao integrada

Esta compilacao liga o menu a ponte UltraBridge do segundo pacote fornecido. Os pedidos passam por JSON e pelo aplicador existente, sem carregar o driver do primeiro executavel. A interface aguarda a resposta em segundo plano e apresenta a mensagem recebida. Uma mensagem de envio nao equivale a confirmacao visual.

Foram vinculados por IDs explicitos 5.545 registros: 5.068 de armas/facas, 448 de herois e 29 de ceu. Itens sem vinculo ficam com Aplicar skin desativado. As miniaturas e os vinculos de aplicacao sao independentes.

## Correcoes de Kar98, Glock e visual livre de herois

Depois de aplicar a skin do heroi, o menu mantem a selecao e confere o avatar a cada quatro segundos enquanto a licenca estiver validada e o jogo estiver aberto. Ao entrar em outra partida, a skin e reaplicada quando o novo avatar fica disponivel. O menu pode ficar oculto por Insert ou F7, mas o programa precisa continuar aberto. Um avatar com a aparencia correta nao e recarregado pela conferencia. Restaurar interrompe essa reaplicacao. A selecao tambem fica aguardando quando aplicada durante uma transicao sem avatar disponivel.

O comportamento passou em testes isolados que simulam troca de partida, avatar identificado com atraso, reset de aparencia e restauracao. A confirmacao visual em uma partida real ainda esta pendente.

Kar98: o template 331100001 foi removido da tabela de facas do componente, preservando o equipamento 103 como arma de fogo. A selecao de corpo a corpo nao deve mais substituir sua selecao. Nomes iguais com diferenca apenas de maiusculas/minusculas sao agrupados no menu.

Glock: as 53 skins receberam vinculos de aplicacao. Os pedidos usam o grupo 4 do catalogo para a validacao de lote; o runtime resolve o equipamento 15 do jogo. Os mesmos aliases confirmados pelo componente sao usados ao gerar os outros vinculos.

Herois: pedidos individuais e em lote enviam cross_hero=true. Isso ativa o caminho de aparencia local do componente mesmo quando o heroi atualmente equipado e outro. O pedido continua validando se a skin pertence ao heroi escolhido; o modo nao muda as habilidades do heroi equipado.

O retorno de arma individual distingue modelos atualizados de escolha aguardando equipamento. Depois de atualizar, reaplique a selecao; se o modelo anterior permanecer, desequipe e equipe novamente a arma para que a fabrica atualizada recrie o visual.

Testes isolados cobriram a colisao Kar98/faca, alias da Glock, atualizacao seletiva, restauracao dos hooks e envio da opcao de visual livre. A confirmacao visual dessas correcoes dentro do jogo ainda depende de teste com o menu atualizado. Os modulos ajustados ficam preservados em runtime_overrides no projeto, e seus hashes estao em backend/manifesto_overrides.json.

Selecione um cartao e use Aplicar skin. Aplicar todas envia as escolhas acumuladas, uma por arma, o ultimo heroi escolhido e o ultimo ceu escolhido. Auto aplicar envia a selecao ao clicar quando a ponte esta livre; fica desligado por padrao. Camuflagens sem vinculo de aplicacao confirmado continuam somente no catalogo.

## Fireborn, Nexus, Pivot e RAZE

O menu agora envia os parametros de nivel, variante e color_set exigidos pelo caminho de artefatos, tanto na aplicacao individual quanto em lote. A selecao de um artefato inicia no Nivel 1 / Padrao original. Para os outros niveis, use Atualizar cores do jogo e escolha uma cor da familia correta. O comando consulta tabelas no jogo e nao troca o visual durante a coleta. Paletas de outras familias nao sao reutilizadas. A aplicacao de artefatos exige treino ou partida, equipamentos/modelos disponiveis e recursos baixados no jogo, conforme verificacoes do componente original.

A opcao Ver fotos da familia extraidas do EXE mostra 19 fotos de modelos de Fireborn, Nexus e Pivot recuperadas do catalogo do primeiro executavel. A galeria nao altera a selecao de aplicacao e nao associa uma foto a um nivel ou cor sem evidencia.

A auditoria confirmou as 96 entradas de facas do catalogo original entre as 112 atuais, e todos os 1.538 PNGs do catalogo original foram preservados. Das 112 entradas atuais, 53 tem vinculo confirmado a previa de modelo/familia; as demais continuam identificadas como sem foto. Os pedidos de artefatos foram testados com um componente simulado para os tres modelos, nivel/variante/cor, isolamento de paletas e lote. Isso nao equivale a confirmacao visual de aplicacao real no jogo.

Configs contem Verificar conexao (sem aplicar), Restaurar visuais e Reabrir como administrador. A reabertura pode solicitar confirmacao do Windows; nao altera configuracoes de seguranca. A elevacao nao garante acesso se existir outro bloqueio. O perfil do jogo e seus bytes esperados sao verificados pelo aplicador antes de executar scripts.

Na verificacao desta sessao, a ponte iniciou corretamente e carregou 17.006 entradas do seu catalogo, com game_calls=0. O teste de conexao retornou erro 5 (Acesso negado), com administrador=false. Nenhum script foi executado dentro do jogo e nenhuma skin foi aplicada nesse teste. A aplicacao visual real ainda nao foi confirmada.

Pedidos e respostas ficam em backend/sessions. Em caso de tempo excedido/estado incerto, novas tentativas ficam bloqueadas naquela instancia; reinicie o jogo antes de repetir. O lote pode atualizar algumas escolhas antes de uma falha; o retorno de falha nao implica desfazer as etapas anteriores. Restaurar visuais solicita ao componente existente que retire seus overrides.

Verificacao: compilacao MSVC x64; teste do carregamento de catalogo e limites das miniaturas; renderizacao DirectX11 exportada para PNG; autoteste da ponte; teste de conexao sem aplicacao; testes isolados do transporte JSON, IDs de 64 bits, lote, resposta ausente/invalida e bloqueio por estado incerto. O programa original e o driver recuperado nao fazem parte deste pacote. O runtime UltraBridge e os modulos necessarios do segundo pacote estao em backend.
# Licenca da loja

## Atualizacao do catalogo

Com o jogo aberto, use Configuracoes > Atualizar catalogo de skins. Se o Windows negar acesso ao jogo, use Reabrir como administrador. O coletor le as tabelas de cosmeticos e o menu recarrega os registros depois da importacao. O filtro Mostrar somente novidades fica disponivel nas configuracoes. Os itens ficam separados por arma, arma branca e heroi, com os vinculos de equipamento conferidos.

A coleta atual adicionou 211 registros: 191 de armas, 9 de armas brancas e 11 de herois. As 40 combinacoes da lista solicitada foram encontradas e vinculadas. Variantes e niveis podem gerar varios registros para o mesmo nome. O arquivo data/novas_skins.csv lista as adicoes e data/novidades_relatorio.json detalha os itens solicitados, conflitos e referencias de imagens.

Faltam miniaturas para 207 registros novos. As referencias de icones do jogo foram exportadas; os arquivos de imagem desses itens ainda precisam ser extraidos. Retratos base de herois continuam identificados na interface. Os vinculos foram conferidos nas tabelas atuais; a aparencia de cada nova skin em partida ainda precisa de verificacao.

O atualizador preserva os dados anteriores, cria copias em backend/catalog_backups e desfaz a importacao se uma etapa falhar. Uma coleta incompleta preserva o catalogo anterior. Favoritos e historico de aplicacao sao mantidos. Atualizar os vinculos preserva a reaplicacao do heroi entre partidas.

O EXE troca o proprio nome ao iniciar, usando oito caracteres hexadecimais aleatorios, como 75abe62e.exe. O arquivo permanece na mesma pasta e o nome anterior desaparece pela renomeacao. Na proxima abertura, execute o arquivo com o nome novo. Atalhos para o nome anterior deixam de funcionar. A logo e o conteudo do executavel sao preservados. Se o Windows bloquear a renomeacao, o menu continua abrindo e registra a falha em host.log. Mantenha OliviaAuth.dll, assets, data e backend junto do EXE.

Ao iniciar, informe a chave no campo e clique em Validar licenca ou pressione Enter. A tela usa a logo da loja e libera o menu apos a validacao da chave e da assinatura ativa. A validacao ocorre em segundo plano. A sessao e renovada a cada 15 segundos enquanto o aplicativo continua executando, inclusive com o menu oculto. Uma falha de heartbeat permite uma tentativa adicional apos um segundo, limitada a uma por minuto. Se a renovacao continuar falhando, a sessao estiver ausente ou a assinatura estiver inativa, o aplicativo volta a tela de licenca e desliga a aplicacao automatica. A confirmacao com uma chave real e com o servidor da loja continua necessaria.

Esta versao usa o SDK de OliviaAuth-CPP-SDK.zip fornecido na pasta SkinChangerSource. Mantenha OliviaAuth.dll junto de SkinChangerVisual.exe. A versao enviada ao servidor e 1.0.0, conforme o exemplo do SDK. O executavel usa o Microsoft Visual C++ Redistributable x64, exigido pela biblioteca recebida.

A chave fica apenas na memoria durante a validacao e deve ser informada a cada abertura. A inicializacao real do SDK retornou sucesso. Os casos de chave recusada, assinatura inativa, chave aceita e sessao revogada passaram em testes com um provedor simulado. O acesso com uma chave valida da loja ainda precisa de confirmacao.

