# Hyper Neiva para Android (celular e Android TV)

Um único APK para celular, tablet e Android TV, feito a partir do mesmo código do PS4. Nada do PS4 é
reescrito: o código do app continua chamando as mesmas funções do sistema (`sceKernel*`, `sceHttp*`,
`sceImeDialog*`...), e uma camada nova, a **plataforma Hyper Neiva (`hn_plat`)**, implementa essas funções
no Android usando SDL2, libcurl e POSIX. A versão do PS4 não muda e continua compilando igual.

A mesma camada também compila no Windows (MSYS2). Isso permite testar o app inteiro no PC antes de cada
APK, e de quebra gera uma versão de Windows atualizada.

## Números de partida (código de 25/11/2026, APP_VER 4.23)

- 144 arquivos de código, cerca de 109 mil linhas, 52 módulos no `build.bat`.
- 108 funções diferentes do sistema do PS4, em 17 grupos: Kernel 24, Http 21, Ime 14, Audio 9, Bgft 7,
  VideoOut 5, Pthread 5, SystemService 4, Pad 4, Sysmodule 3, UserService 2, Proc 2, Net 2,
  CommonDialog 2, AppInstUtil 2, Ssl 1, Https 1.
- Bibliotecas: FFmpeg 5.0 (recompilado, com codificadores), TDLib, libtorrent + Boost, libssh2,
  OpenSSL 1.1.1w, MuPDF, libass, freetype, fribidi, opus, libpng, libjpeg, bzip2, zlib, SDL2
  (áudio e gráficos já têm caminho SDL2 da versão antiga de Windows), mpv (só `video_pplay.cpp`).
- Exclusivo do PS4: GoldHEN, `jailbreak.c`, `kernelrw.c`, instalação de PKG (Bgft/AppInstUtil),
  ventoinha e temperatura do sistema, núcleos `.prx`.

## Decisões

| Decisão | Escolha | Por quê |
|---|---|---|
| Um APK ou dois | Um só | O app já desenha 1920x1080 em memória e já é feito para controle. TV e celular só mudam a entrada |
| Como portar | Camada que implementa as funções `sce*` | O código do app fica igual ao do PS4, e cada correção vale para as duas versões |
| Janela, som e controle | SDL2 2.30 | Já usado no caminho Windows; trata Android TV, gamepads, teclado e toque |
| HTTP | libcurl + OpenSSL | Redirecionamento, HTTPS, proxy e gzip prontos |
| Caminhos `/data/HyperNeiva...` | Tradução no `fopen/open/opendir/stat/mkdir/rename/unlink...` via `--wrap` | Os caminhos estão escritos em centenas de lugares; o `--wrap` já foi usado nas threads (4.21) |
| ABIs | arm64-v8a, armeabi-v7a, x86_64 | Muitas TVs Android rodam sistema de 32 bits; x86_64 serve para o emulador no PC |
| Build | Script próprio (NDK clang + aapt2 + javac + d8 + apksigner), sem Gradle | Reproduz o padrão do `build_pkg.ps1`: sem baixar centenas de dependências do Gradle |
| Android mínimo | API 24 (Android 7.0) | Cobre TVs antigas; SDL2 e as bibliotecas aceitam |
| Pasta de dados | `Android/data/<app>/files/HyperNeiva` e, com permissão de todos os arquivos, `/sdcard/HyperNeiva` | Downloads e mídias ficam acessíveis ao usuário |

## Etapas

### Etapa 0 — Ferramentas no PC
1. JDK 17 (Temurin) em `C:\Android\jdk17`.
2. Android SDK em `C:\Android\Sdk`: cmdline-tools, platform-tools (adb), build-tools 34, platforms;android-34.
3. NDK r27c em `C:\Android\Sdk\ndk\27.2.12479018`.
4. CMake e Ninja do SDK (para bibliotecas que só têm CMake).
5. Chave de assinatura própria (`android/hyperneiva.keystore`, fora do Git) e o script `android/build_apk.ps1`.
6. Imagem x86_64 do emulador Android TV para testes automáticos com capturas de tela.

### Etapa 1 — Camada `hn_plat` (cabeçalhos `orbis/*` e implementações)
Pasta `android/hn_plat/`. Cada grupo testado no PC (MSYS2) antes do Android.
1. **Kernel:** Mkdir, Rmdir, Open, Read, Pread, Pwrite, Lseek, Close, Chmod (POSIX); GetProcessTime
   (`clock_gettime`); Usleep; AvailableFlexibleMemorySize (`/proc/meminfo` + limite do processo);
   memória direta (`malloc` alinhado); temperatura (`/sys/class/thermal`); Dlsym, LoadStartModule,
   StopUnloadModule, GetModuleList (`dlopen`); ExitProcess.
2. **Pthread:** SetPrio/GetPrio (`setpriority`), affinity (`sched_setaffinity`), Self.
3. **VideoOut:** janela SDL2, textura de streaming 1920x1080 ARGB, `SubmitFlip` = enviar e apresentar com
   escala e faixas; `IsFlipPending`; buffers registrados (inclusive os do player de vídeo).
4. **AudioOut:** portas de 48 kHz estéreo 16 bits com a mesma semântica bloqueante do PS4 (blocos de
   256 amostras), mistura e volume; **AudioIn:** captura SDL (permissão de microfone).
5. **Pad:** controle via SDL GameController (DualShock, Xbox, genéricos), controle remoto da TV
   (direcional, OK = X, Voltar = Bolinha, Menu = Triângulo, botões de mídia), teclado físico;
   analógicos 0..255; touchpad; LightBar ignorada; vários controles.
6. **ImeDialog:** teclado do Android num diálogo (Java), com título, texto inicial, limite e resultado
   em UTF-16, mesmo status/resultado do PS4; **CommonDialog:** sem efeito.
7. **UserService:** usuário 1; nome do aparelho.
8. **Http/Https/Ssl/Net:** modelo modelo/conexão/pedido do PS4 sobre libcurl: cabeçalhos,
   redirecionamento, prazos, tamanho do conteúdo, leitura em partes, status, abortar; certificados do
   Android (`/system/etc/security/cacerts`) ou `cacert.pem` embutido.
9. **SystemService:** abrir navegador (Intent ACTION_VIEW); parâmetros (idioma, formato de hora);
   esconder splash; abrir app = abrir outro app Android por pacote.
10. **Bgft/AppInstUtil:** no Android, `.apk` baixado abre o instalador do sistema; `.pkg` mostra
    "PKG só instala no PS4" e fica na pasta de downloads.
11. **Sysmodule:** carregar módulo = sucesso.
12. **Caminhos:** `/data/HyperNeiva`, `/data/pkg`, `/user/data`, `/mnt/usb0`, `/mnt/usb1` e `/` traduzidos
    para as pastas do Android (dados do app, memória interna, cartão SD, pendrive OTG) em todas as
    funções de arquivo da libc (`--wrap`). A raiz do Explorar mostra os armazenamentos do aparelho.
13. **PS4 apenas:** `jailbreak.c`, `kernelrw.c`, ventoinha, GoldHEN e instalação de PKG ficam de fora do
    Android, e as opções somem dos menus (`hnPlataforma()`).

### Etapa 2 — Bibliotecas nativas para Android (3 ABIs)
Scripts em `android/libs/` (um por biblioteca), saída em `android/libs/<abi>/`.
1. SDL2 2.30 (código C e as classes Java).
2. OpenSSL 1.1.1w (a mesma do TDLib) e zlib (do NDK).
3. libcurl 8 com OpenSSL.
4. bzip2, libpng, libjpeg-turbo, freetype, fribidi, harfbuzz, libass, opus.
5. FFmpeg 5.0 com a configuração do PS4 (codificadores do editor) mais `--enable-jni --enable-mediacodec`
   (decodificação por hardware nas TVs fracas, com volta automática para software).
6. TDLib (mesmo commit do PS4, sem os ajustes de PS4).
7. libtorrent 2.1.2 + Boost.
8. libssh2 1.11.1.
9. MuPDF (PDF).
10. libmpv (para o `video_pplay.cpp`), ou o mesmo player do `video.cpp` se o mpv não compilar.
11. Núcleos libretro em `.so` (GBA, NES, SNES, Mega Drive, Master System, Atari, PS1, N64, Saturn, DS)
    a partir de `nucleos_fonte`, carregados com `dlopen` pela `libretro_bridge.cpp`.

### Etapa 3 — Projeto Android (`android/app/`)
1. `AndroidManifest.xml`: atividade em paisagem e tela cheia, `LAUNCHER` + `LEANBACK_LAUNCHER`, banner
   320x180 da TV, `touchscreen required=false`, `gamepad`, permissões (internet, rede, microfone,
   armazenamento/todos os arquivos, wake lock, instalar pacotes, notificações).
2. `HyperNeivaActivity` (filha da `SDLActivity`): tela sempre ligada, modo imersivo, teclado, abrir
   link, instalar APK, pedir permissões, memória disponível, pastas de armazenamento.
3. Ícones e banner a partir de `assets/` e `icon0.png`.
4. `assets/` do app dentro do APK (fontes, imagens, áudio, pacote de emojis), copiados para a pasta de
   dados na primeira execução e quando a versão muda.
5. `build_apk.ps1`: compila os módulos com o NDK (mesma lista do `build.bat`, mais `hn_plat`), liga
   com as bibliotecas, monta o APK, alinha, assina e instala com `adb` quando houver aparelho.

### Etapa 4 — Port do app, módulo por módulo
Compilar cada módulo com `-DHN_ANDROID`, corrigir o que for preciso sem mudar o comportamento no PS4:
gráficos e laço principal; áudio e música; explorar e arquivos; vídeo (FFmpeg + apresentador na
textura SDL); rádio e podcasts; IPTV; Stremio; Telegram; downloads, Dropbox, Google Drive, GitHub;
FTP, SFTP, SSH; torrent; editores de imagem e vídeo; ferramentas (agenda, contatos, gravador,
afinador...); IA; Meet; página do celular e espelhamento; emuladores; escritório 3D; conquistas.

### Etapa 5 — Celular e TV
1. Controle virtual na tela (direcional, X, Bolinha, Quadrado, Triângulo, L1/R1/L2/R2, Options,
   analógicos), que aparece quando a tela é tocada e some com um gamepad.
2. Toque direto nas listas e botões onde for natural (rolar, escolher).
3. Botão Voltar do Android = Bolinha; Home e troca de app pausam o vídeo e o som.
4. Escala: 1920x1080 ajustado à tela, sem esticar, com áreas seguras (entalhe da câmera).
5. Desempenho: apresentação pela GPU (SDL), decodificação por hardware, limite de FPS do menu.
6. Feito em 26/11 (teste20, conferido na TV):
   - Voltar na tela principal e o item SAIR (último do menu, só no Android) perguntam: Fechar o app
     (`finishAndRemoveTask` + fim do laço), Tela inicial (`moveTaskToBack`, o app continua aberto) ou Cancelar.
   - Telegram, Dropbox e Google Drive sem chave abrem direto os campos do serviço em Chaves de API
     (`chavesAbrirServico`); a Bolinha volta para onde estava. Vale também para o PS4.
   - Piano: com teclado físico, cada tecla é uma nota fixa, 88 notas do Lá0 ao Dó8 (mapa em
     `plat_pad.c`, H = Dó4); Esc sai. Faixa com as 88 teclas e o nome da tecla do PC embaixo do piano.
     Setas ficam de fora (são o direcional do remoto). Cada nota soa pelo menos 120 ms.
7. Feito em 26/11 (teste24, conferido na TV), código comum ao PS4:
   - Previsão do tempo: na lista de cidades, Direita entra nas horas (Esq/Dir anda pelas 24 horas, a janela
     de 10 acompanha), Baixo vai aos 7 dias. No gráfico, Baixo: gráfico > horas > dias; os 7 dias numa linha.
   - Ferramentas: Cima no topo da calculadora, do relógio e do QR sobe para as abas (amarelas); Esq/Dir troca,
     Baixo volta. L1/R1 continuam.
   - Gravador: X grava/pausa/continua, Quadrado para e salva. Lista à direita (Direita entra): X toca/para,
     Quadrado 2x apaga, Triângulo "Enviar para" Telegram (Mensagens salvas), Dropbox ou Google Drive
     (upload multipart novo em network.cpp). Envio para Telegram e Drive não testado: a TV não tem as chaves.
   - Toque do remoto: além dos 70 ms, o aperto fica até o app ler o controle 2 vezes (tela pesada perdia toques).
   - O build_apk.ps1 não recompila o .cpp quando só um .h incluído muda (ex.: ferramentas_ps4.h no extra.cpp):
     mude a data do .cpp antes.
8. Feito em 26/11 (teste28, conferido na TV):
   - EXTRA > Controles (controles_tela.h, incluído no network.cpp): este aparelho (volume, mudo, mídia, entradas
     HDMI/TV pelo TvInputManager, atalhos de configurações), PC pelo HyperNeivaPC (teclas de volume e mídia do
     Windows, setas, Alt+Tab, Win+L, digitar), outros Hyper Neiva (rota /aparelho nova; texto pelo /t; espelhar o
     controle inteiro pelo /b), Roku (ECP 8060) e DLNA (RenderingControl/AVTransport). Busca por SSDP + IP manual.
   - EXTRA > Apps instalados: grade com ícones (PackageManager), abrir, informações, desinstalar. No PS4 abre
     JOGAR > PS4 NATIVO.
   - Navegador ao lado (WebView, Android): links do Telegram e Triângulo em Chaves > Telegram (my.telegram.org).
     Menu: usar a página, copiar seleção, colar no campo, colar o código do Telegram, pegar api_id/api_hash.
   - Atualização: 90 s depois de abrir consulta releases/latest de marconeivajp/hyperneivaps4 e oferece o .apk
     (Android) ou .pkg (PS4) mais novo. Versão: -DHN_VERSAO_NUM no build_apk.ps1; no PS4, APP_VER do param.sfo.
   - Bloco de notas estilo Docs (bloco_de_notas.cpp reescrito): página, títulos (# e ##), lista (- ), barra de
     ferramentas, desfazer, abre .docx/.odt/.md e salva .txt/.docx.
   - OK do remoto segurado 0,55 s = Triângulo (opções). Escritório 3D: WASD, espaço pula, J usa, Shift corre.
   - Corrigido: no Android o network.cpp usava os números de socket do PS4 (SO_RCVTIMEO etc.); sem tempo limite
     os sockets do servidor remoto e do SSDP podiam travar.
   - Não testado na TV (o adb não segura teclas): OK segurado e WASD. Espelhar o controle não foi testado para
     não mexer no PS4 do usuário. Telegram/Drive: a TV não tem as chaves.
9. Feito em 26/11 (teste30, conferido na TV):
   - Chaves > Telegram abre o my.telegram.org ao lado sozinho (fecha ao sair do formulário). Em qualquer tela com
     o navegador aberto: Direita seleciona (faixa azul), OK passa o controle à página, Esquerda/Bolinha desfaz.
   - Explorar: "Raiz" era "/" (o Android não deixa ler, aparecia "sem permissão de root"). Agora é "Memória
     interna" = /mnt/interno, traduzido em plat_paths.c. Sem permissão de arquivos aparece "Liberar acesso a
     todos os arquivos" (Android 11+: tela do sistema; antes: pedido comum ou informações do app).
   - Não testado na TV: o item "Liberar acesso" (a TV, Android 9, já tem a permissão).
   - teste31: no my.telegram.org o WebView injeta AJUSTE_TELEGRAM (HyperNeivaActivity.java, onPageFinished): país
     começa em Brasil (+55) e a busca de país escolhe sozinha com um resultado só (ou Enter/sair do campo) e
     passa o cursor ao telefone. O Enter do teclado da TV não chegava à página. Conferido na TV (351 = Portugal).
   - teste32: AJUSTE_GERAL em toda página do navegador ao lado: campo focado rola para perto do topo (o teclado
     da TV cobre a metade de baixo), com 70vh de espaço no fim. No my.telegram.org, Baixo no botão do país vai
     para o telefone em vez de abrir a busca. Conferido na TV.
   - teste33-35: Voltar no navegador só devolve o controle ao app (nunca volta a página; no Telegram perdia a etapa
     do código); se o teclado estava aberto, só fecha o teclado. OK num campo abre o teclado. Esquerda na beira
     da página volta ao app (HnPonte.voltarApp). Contorno laranja no foco. Caixa de digitação do app: botão
     "Colar: ..." com foco quando há texto copiado (o teclado da TV prendia as setas). "Pegar api_id e api_hash"
     lê data-copy/data-value (o site novo mascara o hash). WebView com depuração ligada (adb + CDP).
     Conferido: contorno, Voltar; leitura das chaves pela página real; botão Colar (teste36).
   - teste37-39: campo alcançado pelas setas recebe inputmode="none" (o WebView abria o teclado sozinho); o OK é
     tratado em onKeyPreIme (o teclado do sistema consumia o OK antes da página), tira a marca e refoca, e o
     teclado abre. Botões focados ganham fundo amarelo (o contorno de fora era cortado). Chaves > serviços:
     linha "Concluir" (Telegram: "Concluir e entrar no Telegram") confere os campos e abre o serviço.
     Conferido na TV: campo sem teclado ao chegar pelas setas. Falta conferir: OK abrindo o teclado (teste38)
     e Concluir.
   - teste40-41: EXTRA em 4 grupos (extra.cpp: EXTRA_GRUPO_ITENS; Comunicação, Mídia e criação, Utilidades,
     Aparelhos e sistema). Bolinha no grupo volta aos grupos (extraVoltarGrupo em controle.cpp); o menu principal
     abre sempre nos grupos (extraAbrirInicio). Saída das Ferramentas usa voltarNavegacao (sobrava uma entrada na
     pilha e o EXTRA pedia uma Bolinha a mais). Conferido na TV.
   - teste42: grupos refeitos a pedido: Comunicação (Telegram, Meet, IA), Criação (editor de vídeo, editor de
     imagem, gravador), Entretenimento (IPTV, piano), Utilidades (ferramentas, tempo), Aparelhos e sistema
     (controles, apps, teste de controle, ventoinha, chaves de API). Nomes curtos. O gravador abre direto
     (ferramentasAbrirGravador) e ao sair volta ao grupo. Conferido na TV.
   - teste43-44: Gravador com modos: Áudio, Câmera (vídeo), Foto, Gravar a tela, Print da tela, Tela + câmera +
     áudio. Java novo: android/app/src/.../Captura.java (Camera2 + MediaRecorder; MediaProjection com serviço
     em primeiro plano Captura$Servico, tipo mediaProjection|microphone; cada captura pede a confirmação do
     sistema). C: hnPlatCaptura/CapturaPrevia/CapturaEstado/TemCamera; ftCapturaTick roda em hnCamadaControles
     e abre/fecha a prévia. Arquivos em HyperNeiva/ferramentas/gravacoes (video_, foto_, tela_, print_, tudo_);
     .mp4 abre no player, .jpg/.png no editor de imagem. PS4: só áudio (avisa SHARE).
     Conferido na TV: modos, "sem câmera", janela de confirmação e recusa. Falta: gravar/printar de verdade
     (precisa do usuário aceitar a janela) e câmera num celular.
   - Celular (arm64) rodava o teste da plataforma: o build_apk.ps1 empacotava apk\lib inteira, com um
     libmain.so de teste (SoPlataforma) antigo em arm64-v8a. Corrigido: só entram as ABIs do build (teste45).
     Pendente: as bibliotecas arm64 (android_libs\arm64-v8a) só têm 9 de 31 (faltam FFmpeg, TDLib, torrent,
     MuPDF, libass, libssh2...). Até compilar, o APK é só armeabi-v7a (celular 64 bits roda em modo 32).
   - teste46-47 (celular): toque direto. plat_pad.c separa os dedos: gesto no quadro (toque curto = hnPlatToqueTap,
     arrasto = hnPlatToqueRolar, um passo a cada 95 px) ou controle virtual. menu_grafico_layout.cpp registra o
     retângulo de cada item desenhado (hnRegistrarAlvo) e hnToqueNaLista seleciona; controles_tela.h injeta X
     (hnPlatPadInjetar) e os passos (um a cada 110 ms). Deitado: controle virtual escondido, botão "..." no canto
     (1868,130) liga. Em pé (manifesto fullUser + SDL_HINT_ORIENTATIONS): quadro no topo e controle desenhado
     pelo SDL embaixo (hnPlatPadDesenharRetrato, símbolos do PS4). Conferido na TV com adb input tap/swipe:
     toque abre item, arrasto anda 3, botão liga o controle. Em pé não testado (TV não gira).
     Fora das listas (Ferramentas, Chaves, Tempo...) o toque ainda não age: só arrasto e controle virtual.
10. Celular em pé, etapas 1 e 2 (teste48-49):
   - Base: hnQuadroW/hnQuadroH (graphics.cpp) no lugar de 1920/1080 em desenharTexto, desenharRedimensionado(+
     Espelhado, Disco), desenharTextoAlinhadoAnimado e desenharIcone; no PS4 ficam 1920x1080. O quadro vertical
     usa os mesmos 1920*1080 pixels com a proporção do celular (hnPlatRetratoDims; 20:9 dá ~990x2092).
     plat_video.c: hnPlatQuadroRetrato marca o flip; textura própria, tela cheia, sem controle virtual; o
     toque usa hnQuadroAtualW/H. configuracao/forcar_retrato.txt força o modo em pé (teste na TV).
   - Navegação em pé: menu_retrato.h (incluído no fim do menu_grafico.cpp; gancho hnRetratoQuadro no main.cpp,
     só HN_ANDROID). Cabeçalho (voltar, título, hora; caminho no Explorar), itens grandes de toque com ícone,
     rodapé Opções/Voltar (Sair na raiz), barra de download, aviso e menu de opções vindo de baixo. Toques via
     hnAlvoRegistrar (painel 2 opção, 3 voltar, 4 opções); hnToqueNaLista devolve o botão. Passos de arrasto
     só quando o anterior foi solto (hnPlatPadLivre). Conferido na TV (modo forçado): menu, Extra, grupos,
     Explorar, Voltar, Opções (abre e fecha tocando fora), arrasto de 11 itens.
   - Telas sem versão em pé (rtSuporta): seguem no quadro deitado com o controle embaixo. Próxima etapa (3):
     Gravador, Ferramentas, Telegram, Tempo, Chaves, IA, Controles, player, editores...
11. Etapa 3, Ferramentas (teste50-51): menu_retrato.h exporta hnRtCabecalho/Rodape/Aviso/Ret/Texto/Linha;
   ferramentas_ps4.h tem o módulo em pé no fim (ferramentasSuportaRetrato, ferramentasRenderizarRetrato) e
   hnToqueAlvoExtra (painéis 10-21: menu, teclas e abas da calculadora, abas do relógio, modos/botões/arquivos/
   menu do gravador, cronômetro, + e - do timer, alarmes). ftCaixa/ftFundo usam hnQuadroW/H. Em pé: menu das
   Ferramentas, Gravador (modos em botões, prévia da câmera na tela vertical, arquivos com botão de opções e
   menu vindo de baixo), Relógio (4 abas; timer com + e -; alarmes com chave) e Calculadora básica (teclas
   redistribuídas). Conferido na TV (modo forçado): menu, Relógio, Timer +2 min, 7+2=9, Gravador, modos,
   menu do arquivo. Ainda deitadas: Afinador, Contatos, Caixa, Terminal, QR, Agenda e as abas Conversão,
   Financeiro, Cotações e Ações da calculadora.
12. Etapa 3, resto das Ferramentas (teste52): em pé também Afinador, Caixa de entrada, Terminal (atalhos
   help/dir/date/ver/cls), QR (4 abas; QR centrado pelo `remotoQrLado`, que agora desenha em hnQuadroW/H),
   Contatos (lista, menu, formulário com tags e limpar campo, gerenciador de tags/campos), Agenda (calendário
   de toque, eventos do dia, menu, formulário com + e - na data/hora, cores, repetição e lembretes) e as abas
   Conversão, Financeiro, Cotações e Ações (unidades numa folha vinda de baixo; gráfico com hnRtLinha).
   Painéis 22-51 em hnToqueAlvoExtra; 22 = botão direto. controles_tela.h injeta também Esquerda, Direita,
   L1, R1, L2 e R2 (códigos 7-12). O teclado do Android não deixa mais a tela deitada. Continuam deitados só o
   calendário de período e o print das cotações. teste53-54: o aviso fica acima dos botões de ação e
   antes das folhas; o código de barras cabe na largura (18 unidades por par, não 14; vale também deitado);
   o menu das Ferramentas anda de 1 em 1 em pé; o arrasto passa por hnFerramentasRolar: rola os formulários
   (contato, evento) e anda nas listas parando nas pontas, sem dar a volta. Conferido na TV (modo forçado):
   todas as telas, teclado sobre a tela em pé, criar e apagar contato, tag, mensagem e evento, cotações reais.

### Etapa 6 — Testes
1. Cada grupo da `hn_plat` com teste no PC.
2. App inteiro no Windows (MSYS2) com a mesma camada.
3. Emulador Android TV (x86_64): instalar, abrir, navegar com teclas e capturar telas por `adb`.
4. Aparelhos do usuário por `adb` sem fio (celular e TV).
5. Logs: os mesmos arquivos de `HyperNeiva/` e o `logcat`.

### Etapa 7 — Entrega
1. APK assinado com `versionName` = APP_VER e `versionCode` crescente.
2. Release no GitHub com o APK (só quando pedido).
3. Guia `android/COMPILAR_ANDROID.md`.

## Ordem de execução
0 → 1 (testada no PC) → 2 → 3 → 4 (base: gráficos, controle, áudio, explorar) → primeiro APK abrindo
na TV → restante da 4 → 5 → 6 → 7.

## Estado
Atualizado a cada etapa concluída.

| Etapa | Estado |
|---|---|
| 0 Ferramentas | Pronto: JDK 17, Android SDK (build-tools 34, platform 34), NDK 27.2, CMake 3.22 em `C:\Android` |
| 1 hn_plat | Pronta e testada na TV (tela, som, arquivos, teclado, cópia do `app0`). Extras do port: `plat_compat.c` (jailbreak, `sysctl` aleatório, CRC32 do 7z), `plat_rar.c` (hn_rar, que no PS4 fica no `kernelrw.c`), `hn_main_c.h` (ligação C do `main`) |
| 2 Bibliotecas | **armv7 completo**: SDL2, OpenSSL, curl, libpng, libjpeg, freetype, harfbuzz, opus, bzip2, fribidi, libass (`compilar_manual.sh`), FFmpeg 5.0 com libass/HTTPS/MediaCodec, sem Vulkan (`compilar_ffmpeg.sh`), libssh2, MuPDF 1.27 (`compilar_mupdf.sh`), libtorrent 2.1.2 (`compilar_libtorrent.py`), TDLib (`compilar_tdlib.py`; fonte limpo + arquivos gerados do `td_ps4`). arm64: SDL2, OpenSSL, curl, imagem/texto. Faltam: o resto em arm64/x86_64 e os núcleos libretro como `.so` |
| Teste na TV | TCL BeyondTV, Android 9, **armv7 (32 bits)**, 2 GB: APK de teste da plataforma abriu (tela OpenGL ES 2, som 48 kHz, arquivo gravado, teclado, `app0` copiado). adb pela rede em 192.168.1.102:5555 (Depuração USB ligada; a TV desliga o adb quando entra em repouso). `versionCode` = minutos desde 2026, para todo APK novo instalar por cima |
| 3 Projeto Android | Pronto: `build_apk.ps1` sem Gradle, manifesto, Java, ícone e banner, assinatura |
| 4 Port | Os 52 módulos compilam para armv7. Mudanças no código comum, todas sob `HN_ANDROID` ou neutras no PS4: SSE só no x86 (`graphics.cpp`, `video.cpp`), pool de threads só no PS4, `video_pplay` (mpv) só no PS4, núcleo GBA embutido só no PS4 (no Android vem como `.so`), casts de `strrchr`. Link igual ao do PS4: `--allow-multiple-definition` e ordem dos objetos da linha do `ld.lld` do `build.bat` |
| App completo na TV (26/11) | Abre, menu completo, fontes e imagens, remoto (setas, OK, Voltar), Explorar (USB0 = pendrive), relógio com o fuso do aparelho. Vídeo: 720p, 1080p H.264 e 1080p HEVC a 24/30 FPS, sem descarte, A/V em sincronia |
| 5 Celular e TV | Feito na TV: toque mínimo de 70 ms por tecla (o remoto manda descer e subir juntos), fuso do aparelho em `sceSystemServiceParamGetInt(4)`. Vídeo no Android: MediaCodec desenhando numa `SurfaceView` atrás da tela do SDL (translúcida, buraco com alfa 0); sem superfície, software com o YUV convertido e escalado na GPU (textura IYUV/NV12). O apresentador não repete flip no Android e, quando só o quadro muda, manda só o vídeo. A tela envia à GPU só os retângulos que mudaram. Som: a fila de cada porta aceita a maior rajada do AudioTrack (a TV pede 3072 quadros de 64 em 64 ms; com 4 blocos o vídeo andava a 0,43x). Diagnóstico: `HyperNeiva/diagnostico_android.txt` liga medições no log; `sem_mediacodec.txt` força software. Falta: conferir a olho o HEVC (o `screencap` não captura esse plano) e a janela pequena (PiP); controle virtual e raízes do Explorar no celular |
| 6 Testes | — |
| 7 Entrega | — |
