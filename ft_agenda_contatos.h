// HYPER NEIVA - AGENDA E CONTATOS (FERRAMENTAS)
// Port da agenda e dos contatos do Hyper Neiva de PC (hyperneivawindows/ferramentas.c), com os mesmos
// arquivos e o mesmo formato: dá para copiar a pasta entre o PC e o PS4.
//  - Agenda: várias agendas, eventos e tarefas com cor, término, repetição (dia/mês/ano/a cada N dias),
//    e-mails, telefones e lembretes (1 dia, 12 h, 1 h, 30 min, 10 min antes e na hora).
//  - Contatos: nome, telefone, e-mails, etiquetas (tags), campos personalizados, ordem e filtro.
// Incluído pelo ferramentas_ps4.h, depois das utilidades (ftCaixa, ftTopo, ftImeAbrir...).
#pragma once

#define AG_PASTA FT_RAIZ "/agendas"
#define CT_ARQUIVO FT_RAIZ "/contatos.txt"
#define CT_TAGS FT_RAIZ "/tags.txt"
#define CT_CAMPOS_ARQ FT_RAIZ "/campos.txt"

// Teclado: modos próprios (acima dos do ferramentas_ps4.h).
enum {
    FT_IME_AG_NOME = 100, FT_IME_AG_DESC, FT_IME_AG_EMAILS, FT_IME_AG_FONES, FT_IME_AG_REPDIAS,
    FT_IME_AG_NOVA_AGENDA, FT_IME_AG_RENOMEAR_AGENDA,
    FT_IME_CT_NOME, FT_IME_CT_FONE, FT_IME_CT_EMAILS, FT_IME_CT_CAMPO,
    FT_IME_CT_NOVA_TAG, FT_IME_CT_NOVO_CAMPO, FT_IME_CT_RENOMEAR
};

// ======================================================================= utilidades
static void agLimparPipe(char* dst, const char* src, int sz) {
    int o = 0;
    for (int i = 0; src && src[i] && o < sz - 1; i++) dst[o++] = (src[i] == '|' || src[i] == '\n' || src[i] == '\r') ? ' ' : src[i];
    dst[o] = 0;
}
// Dias desde 1970-01-01 (calendário civil, sem fuso horário).
static long agDia(int a, int m, int d) {
    a -= m <= 2;
    long era = (a >= 0 ? a : a - 399) / 400;
    long yoe = a - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void agCivil(long z, int* a, int* m, int* d) {
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = yoe + era * 400;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *a = (int)(y + (*m <= 2));
}
static int agDiaSemana(long z) { long w = (z + 4) % 7; return (int)(w < 0 ? w + 7 : w); }   // 0 = domingo
static int agDiasNoMes(int m, int a) {
    if (m == 2) return ((a % 4 == 0 && a % 100 != 0) || a % 400 == 0) ? 29 : 28;
    return (m == 4 || m == 6 || m == 9 || m == 11) ? 30 : 31;
}
static int agCmpSemCaixa(const char* a, const char* b) {
    for (; *a && *b; a++, b++) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y) return x - y;
    }
    return (unsigned char)tolower((unsigned char)*a) - (unsigned char)tolower((unsigned char)*b);
}
static uint64_t agAgoraMs(void) { return (uint64_t)time(NULL) * 1000ull + (uint64_t)((ftSegundos() - floor(ftSegundos())) * 1000.0); }

// ======================================================================= AGENDA: dados
#define AG_MAX_EVENTOS 300
#define AG_MAX_AGENDAS 30
#define AG_NOTIF 6
static const int agNotifMin[AG_NOTIF] = { 1440, 720, 60, 30, 10, 0 };
static const char* agNotifNomes[AG_NOTIF] = { "1 dia antes", "12 horas antes", "1 hora antes", "30 min antes", "10 min antes", "No horario" };
#define AG_CORES 10
static const uint32_t agCores[AG_CORES] = { 0xFFE53935, 0xFFD81B60, 0xFF8E24AA, 0xFF5C6BC0, 0xFF2196F3,
                                             0xFF009688, 0xFF43A047, 0xFFFBC02D, 0xFFFB8C00, 0xFF9E9E9E };
static const char* agCorNomes[AG_CORES] = { "Vermelho", "Rosa", "Roxo", "Indigo", "Azul", "Verde agua", "Verde", "Amarelo", "Laranja", "Cinza" };
#define AG_REP 5
static const char* agRepNomes[AG_REP] = { "Nunca", "Todo dia", "Todo mes", "Todo ano", "Personalizado (a cada N dias)" };

struct AgEvento {
    int ano, mes, dia, hora, minuto, segundo;
    int anoF, mesF, diaF, horaF, minutoF, segundoF;
    int cor, rep, repDias, notifMask, tipo;   // tipo: 0 evento, 1 tarefa
    char nome[128], desc[256], emails[256], phones[256];
};
struct AgAgenda { int id; char nome[64]; };

static AgEvento* agEv = NULL;
static int agTotal = 0;
static AgAgenda agAgendas[AG_MAX_AGENDAS];
static int agAgendasTotal = 0, agAtual = 0;
static char agArquivo[220] = "";
static bool agCarregado = false;
static time_t agDisparado[AG_MAX_EVENTOS][AG_NOTIF];   // último lembrete dado (por ocorrência)
static char agBanner[256] = "";
static uint64_t agBannerAte = 0;

static void agCarregarEventos(void);
static void agSalvarIndex(void) {
    ftMkdirs(AG_PASTA);
    FILE* f = fopen(AG_PASTA "/index.txt", "w");
    if (!f) return;
    for (int i = 0; i < agAgendasTotal; i++) fprintf(f, "%d|%s\n", agAgendas[i].id, agAgendas[i].nome);
    fclose(f);
}
static void agCarregarAgendas(void) {
    ftMkdirs(AG_PASTA);
    agAgendasTotal = 0;
    FILE* f = fopen(AG_PASTA "/index.txt", "r");
    if (f) {
        char linha[200];
        while (fgets(linha, sizeof(linha), f) && agAgendasTotal < AG_MAX_AGENDAS) {
            int id; char nm[64];
            if (sscanf(linha, "%d|%63[^\r\n]", &id, nm) == 2) {
                agAgendas[agAgendasTotal].id = id;
                agLimparPipe(agAgendas[agAgendasTotal].nome, nm, 64);
                agAgendasTotal++;
            }
        }
        fclose(f);
    }
    if (agAgendasTotal == 0) { agAgendas[0].id = 1; strcpy(agAgendas[0].nome, "Principal"); agAgendasTotal = 1; agSalvarIndex(); }
    if (agAtual >= agAgendasTotal) agAtual = 0;
    snprintf(agArquivo, sizeof(agArquivo), AG_PASTA "/agenda_%d.txt", agAgendas[agAtual].id);
}
static void agGarantir(void) {
    if (agCarregado && agEv) return;
    if (!agEv) agEv = (AgEvento*)calloc(AG_MAX_EVENTOS, sizeof(AgEvento));
    if (!agEv) return;
    agCarregarAgendas();
    agCarregarEventos();
    agCarregado = true;
}
static void agCarregarEventos(void) {
    agTotal = 0;
    memset(agDisparado, 0, sizeof(agDisparado));
    if (!agEv) return;
    FILE* f = fopen(agArquivo, "r");
    if (!f) return;
    static char linha[2048];
    while (fgets(linha, sizeof(linha), f) && agTotal < AG_MAX_EVENTOS) {
        linha[strcspn(linha, "\r\n")] = 0;   // senão o fim de linha vira espaço no último campo
        int v[17];
        if (sscanf(linha, "%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8],
                   &v[9], &v[10], &v[11], &v[12], &v[13], &v[14], &v[15], &v[16]) != 17) continue;
        char* p = linha; int barras = 0;
        while (*p && barras < 17) { if (*p == '|') barras++; p++; }
        if (!*p) continue;
        char* partes[4] = { p, NULL, NULL, NULL }; int n = 1;
        for (char* q = p; *q && n < 4; q++) if (*q == '|') { *q = 0; partes[n++] = q + 1; }
        if (n < 2) continue;
        AgEvento* e = &agEv[agTotal];
        e->ano = v[0]; e->mes = v[1]; e->dia = v[2]; e->hora = v[3]; e->minuto = v[4]; e->segundo = v[5];
        e->anoF = v[6]; e->mesF = v[7]; e->diaF = v[8]; e->horaF = v[9]; e->minutoF = v[10]; e->segundoF = v[11];
        e->cor = v[12] >= 0 && v[12] < AG_CORES ? v[12] : 0; e->rep = v[13] >= 0 && v[13] < AG_REP ? v[13] : 0;
        e->repDias = v[14] > 0 ? v[14] : 1; e->notifMask = v[15]; e->tipo = v[16] ? 1 : 0;
        agLimparPipe(e->nome, partes[0], sizeof(e->nome));
        agLimparPipe(e->desc, partes[1], sizeof(e->desc));
        agLimparPipe(e->emails, partes[2] ? partes[2] : "", sizeof(e->emails));
        agLimparPipe(e->phones, partes[3] ? partes[3] : "", sizeof(e->phones));
        agTotal++;
    }
    fclose(f);
}
static void agSalvarEventos(void) {
    if (!agEv) return;
    ftMkdirs(AG_PASTA);
    FILE* f = fopen(agArquivo, "w");
    if (!f) { ftAviso("Nao consegui salvar a agenda."); return; }
    for (int i = 0; i < agTotal; i++) {
        AgEvento* e = &agEv[i];
        char n[128], d[256], em[256], ph[256];
        agLimparPipe(n, e->nome, sizeof(n)); agLimparPipe(d, e->desc, sizeof(d));
        agLimparPipe(em, e->emails, sizeof(em)); agLimparPipe(ph, e->phones, sizeof(ph));
        fprintf(f, "%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%s|%s|%s|%s\n",
                e->ano, e->mes, e->dia, e->hora, e->minuto, e->segundo, e->anoF, e->mesF, e->diaF, e->horaF, e->minutoF, e->segundoF,
                e->cor, e->rep, e->repDias, e->notifMask, e->tipo, n, d, em, ph);
    }
    fclose(f);
    memset(agDisparado, 0, sizeof(agDisparado));
}
static void agTrocar(int idx) {
    if (idx < 0 || idx >= agAgendasTotal) return;
    agAtual = idx;
    snprintf(agArquivo, sizeof(agArquivo), AG_PASTA "/agenda_%d.txt", agAgendas[idx].id);
    agCarregarEventos();
}
static void agNovaAgenda(const char* nome) {
    if (agAgendasTotal >= AG_MAX_AGENDAS) { ftAviso("Limite de 30 agendas."); return; }
    int id = 1;
    for (int i = 0; i < agAgendasTotal; i++) if (agAgendas[i].id >= id) id = agAgendas[i].id + 1;
    agAgendas[agAgendasTotal].id = id;
    agLimparPipe(agAgendas[agAgendasTotal].nome, nome, 64);
    agAgendasTotal++;
    agSalvarIndex();
    agTrocar(agAgendasTotal - 1);
}
static void agExcluirAgenda(void) {
    if (agAgendasTotal <= 1) { ftAviso("Precisa ficar pelo menos uma agenda."); return; }
    remove(agArquivo);
    for (int i = agAtual; i < agAgendasTotal - 1; i++) agAgendas[i] = agAgendas[i + 1];
    agAgendasTotal--;
    agSalvarIndex();
    agTrocar(agAtual >= agAgendasTotal ? agAgendasTotal - 1 : agAtual);
}

// Próxima ocorrência (igual ao PC): o horário do evento ou da repetição mais próxima de agora.
static time_t agOcorr(const AgEvento* e, time_t agora) {
    struct tm et; memset(&et, 0, sizeof(et));
    et.tm_year = e->ano - 1900; et.tm_mon = e->mes - 1; et.tm_mday = e->dia;
    et.tm_hour = e->hora; et.tm_min = e->minuto; et.tm_sec = e->segundo; et.tm_isdst = -1;
    time_t base = mktime(&et);
    if (base == (time_t)-1 || e->rep == 0) return base;
    struct tm o; struct tm* nw = localtime(&agora); if (!nw) return base; o = *nw;
    o.tm_hour = e->hora; o.tm_min = e->minuto; o.tm_sec = e->segundo; o.tm_isdst = -1;
    time_t r;
    if (e->rep == 1) { r = mktime(&o); if (r < agora - 90) { o.tm_mday++; r = mktime(&o); } }
    else if (e->rep == 2) { o.tm_mday = e->dia; r = mktime(&o); if (r < agora - 90) { o.tm_mday = e->dia; o.tm_mon++; r = mktime(&o); } }
    else if (e->rep == 3) { o.tm_mon = e->mes - 1; o.tm_mday = e->dia; r = mktime(&o); if (r < agora - 90) { o.tm_year++; r = mktime(&o); } }
    else {
        long n = e->repDias > 0 ? e->repDias : 1;
        double dd = difftime(agora, base) / 86400.0;
        long k = dd > 0 ? (long)(dd / (double)n) : 0;
        r = base + (time_t)(k * n) * 86400;
        if (r < agora - 90) r += (time_t)n * 86400;
    }
    return r < base ? base : r;   // repetição não começa antes do primeiro dia
}
// O evento acontece neste dia? (com repetições; o PC só marcava o dia em que foi criado)
static bool agOcorreNoDia(const AgEvento* e, int d, int m, int a) {
    long dia = agDia(a, m, d), ini = agDia(e->ano, e->mes, e->dia);
    if (dia == ini) return true;
    if (dia < ini) return false;
    switch (e->rep) {
    case 1: return true;
    case 2: return d == e->dia;
    case 3: return d == e->dia && m == e->mes;
    case 4: { long n = e->repDias > 0 ? e->repDias : 1; return (dia - ini) % n == 0; }
    default: {
        // Evento de vários dias (término depois do início) aparece em todos eles.
        long fim = agDia(e->anoF, e->mesF, e->diaF);
        return e->anoF > 0 && fim > ini && dia <= fim;
    }
    }
}
static int agEventosDoDia(int d, int m, int a, int* lista, int max) {
    int n = 0;
    if (!agEv) return 0;
    for (int i = 0; i < agTotal && n < max; i++) if (agOcorreNoDia(&agEv[i], d, m, a)) lista[n++] = i;
    for (int i = 1; i < n; i++) {   // por horário
        int x = lista[i], j = i - 1;
        while (j >= 0 && agEv[lista[j]].hora * 60 + agEv[lista[j]].minuto > agEv[x].hora * 60 + agEv[x].minuto) { lista[j + 1] = lista[j]; j--; }
        lista[j + 1] = x;
    }
    return n;
}

// Lembretes: chamado pelo laço principal (main.cpp), em qualquer tela do app.
static void agVerificarLembretes(void) {
    static uint64_t proximo = 0;
    uint64_t agoraMs = agAgoraMs();
    if (agoraMs < proximo) return;
    proximo = agoraMs + 2000;
    agGarantir();
    if (!agEv) return;
    time_t agora = time(NULL);
    for (int i = 0; i < agTotal; i++) {
        AgEvento* e = &agEv[i];
        if (!e->notifMask) continue;
        time_t ev = agOcorr(e, agora);
        if (ev == (time_t)-1) continue;
        for (int k = 0; k < AG_NOTIF; k++) {
            if (!(e->notifMask & (1 << k))) continue;
            time_t gatilho = ev - (time_t)agNotifMin[k] * 60;
            double diff = difftime(agora, gatilho);
            if (diff < 0 || diff >= 120 || agDisparado[i][k] == gatilho) continue;
            agDisparado[i][k] = gatilho;
            struct tm* t = localtime(&ev);
            snprintf(agBanner, sizeof(agBanner), "LEMBRETE: %.80s (%s) - %02d/%02d %02d:%02d", e->nome, agNotifNomes[k],
                     t ? t->tm_mday : e->dia, t ? t->tm_mon + 1 : e->mes, e->hora, e->minuto);
            agBannerAte = agoraMs + 15000;
            snprintf(msgStatus, sizeof(msgStatus), "%.120s", agBanner);
            msgTimer = 600;
            ftLog(agBanner);
        }
    }
}

// ======================================================================= CONTATOS: dados
#define CT_MAX 500
#define CT_CAMPOS 16
#define CT_CAT 64
struct CtContato {
    char nome[128], telefone[64], emails[256], tags[256];
    char cl[CT_CAMPOS][64];    // rótulo do campo (do catálogo)
    char cv[CT_CAMPOS][128];   // valor
    long long adicionado;
};
static CtContato* ctC = NULL;
static int ctTotal = 0;
static char ctTags[CT_CAT][64]; static int ctTagTotal = 0;
static char ctCampos[CT_CAT][64]; static int ctCampoTotal = 0;
static int ctSort = 0;           // 0 alfabético, 1 data, 2 tag, 3 campo
static char ctFiltro[64] = "";   // tag do filtro ("" = todas)
static int ctOrd[CT_MAX]; static int ctOrdTotal = 0;
static const char* ctSortNomes[4] = { "Alfabetico", "Data (recentes)", "Tag", "Campo" };

static void ctSalvar(void) {
    if (!ctC) return;
    ftMkdirs(FT_RAIZ);
    FILE* f = fopen(CT_ARQUIVO, "w");
    if (!f) { ftAviso("Nao consegui salvar os contatos."); return; }
    for (int i = 0; i < ctTotal; i++) {
        CtContato* c = &ctC[i];
        char n[128], t[64], e[256], tg[256], l[64], v[128];
        agLimparPipe(n, c->nome, sizeof(n)); agLimparPipe(t, c->telefone, sizeof(t));
        agLimparPipe(e, c->emails, sizeof(e)); agLimparPipe(tg, c->tags, sizeof(tg));
        fprintf(f, "%s|%s|%s|%s", n, t, e, tg);
        for (int k = 0; k < CT_CAMPOS; k++) { agLimparPipe(l, c->cl[k], 64); agLimparPipe(v, c->cv[k], 128); fprintf(f, "|%s|%s", l, v); }
        fprintf(f, "|%s|%lld\n", n, c->adicionado);   // mesmo formato do PC (o nome se repete antes da data)
    }
    fclose(f);
}
static void ctSalvarCatalogo(const char* arq, char lista[][64], int total) {
    ftMkdirs(FT_RAIZ);
    FILE* f = fopen(arq, "w");
    if (!f) return;
    for (int i = 0; i < total; i++) fprintf(f, "%s\n", lista[i]);
    fclose(f);
}
static void ctCarregarCatalogo(const char* arq, char lista[][64], int* total) {
    *total = 0;
    FILE* f = fopen(arq, "r");
    if (!f) return;
    char linha[160];
    while (fgets(linha, sizeof(linha), f) && *total < CT_CAT) {
        int l = (int)strlen(linha);
        while (l > 0 && (linha[l - 1] == '\n' || linha[l - 1] == '\r' || linha[l - 1] == ' ')) linha[--l] = 0;
        if (linha[0]) { snprintf(lista[*total], 64, "%s", linha); (*total)++; }
    }
    fclose(f);
}
static void ctCarregar(void) {
    if (!ctC) ctC = (CtContato*)calloc(CT_MAX, sizeof(CtContato));
    if (!ctC) { ftAviso("Sem memoria para os contatos."); return; }
    ctTotal = 0;
    ctCarregarCatalogo(CT_TAGS, ctTags, &ctTagTotal);
    ctCarregarCatalogo(CT_CAMPOS_ARQ, ctCampos, &ctCampoTotal);
    FILE* f = fopen(CT_ARQUIVO, "r");
    if (f) {
        static char linha[8192];
        const int cap = 4 + 2 * CT_CAMPOS + 2;
        while (fgets(linha, sizeof(linha), f) && ctTotal < CT_MAX) {
            linha[strcspn(linha, "\r\n")] = 0;
            char* partes[64]; int n = 0; char* ini = linha;
            for (char* p = linha; ; p++) {
                if (*p == '|' || *p == 0) {
                    bool fim = *p == 0; *p = 0;
                    if (n < cap) partes[n++] = ini;
                    ini = p + 1;
                    if (fim) break;
                }
            }
            if (n < 4) continue;
            CtContato* c = &ctC[ctTotal]; memset(c, 0, sizeof(*c));
            agLimparPipe(c->nome, partes[0], sizeof(c->nome)); agLimparPipe(c->telefone, partes[1], sizeof(c->telefone));
            agLimparPipe(c->emails, partes[2], sizeof(c->emails)); agLimparPipe(c->tags, partes[3], sizeof(c->tags));
            for (int k = 0; k < CT_CAMPOS; k++) {
                int b = 4 + 2 * k;
                if (b + 1 < n - 2) { agLimparPipe(c->cl[k], partes[b], 64); agLimparPipe(c->cv[k], partes[b + 1], 128); }
            }
            c->adicionado = n >= 5 ? atoll(partes[n - 1]) : 0;
            ctTotal++;
        }
        fclose(f);
    }
    else {
        // Contatos da versão anterior do PS4 (nome|telefone): importa uma vez.
        FILE* v = fopen(FT_CONF "/contatos_hn.txt", "r");
        if (v) {
            char linha[256];
            while (fgets(linha, sizeof(linha), v) && ctTotal < CT_MAX) {
                linha[strcspn(linha, "\r\n")] = 0;
                char* b = strchr(linha, '|'); if (!b) continue; *b = 0;
                CtContato* c = &ctC[ctTotal++]; memset(c, 0, sizeof(*c));
                agLimparPipe(c->nome, linha, sizeof(c->nome)); agLimparPipe(c->telefone, b + 1, sizeof(c->telefone));
                c->adicionado = (long long)time(NULL);
            }
            fclose(v);
            if (ctTotal) { ctSalvar(); ftLog("CONTATOS: importados da versao anterior"); }
        }
    }
}
static bool ctTagTem(const CtContato* c, const char* tag) {
    const char* p = c->tags; int lt = (int)strlen(tag);
    if (!lt) return false;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        const char* ini = p;
        while (*p && *p != ',') p++;
        const char* fim = p; while (fim > ini && fim[-1] == ' ') fim--;
        if ((int)(fim - ini) == lt && strncmp(ini, tag, lt) == 0) return true;
    }
    return false;
}
static void ctTagPor(CtContato* c, const char* tag) {
    if (ctTagTem(c, tag)) return;
    int l = (int)strlen(c->tags);
    if (l + (int)strlen(tag) + 2 >= (int)sizeof(c->tags)) return;
    if (l) strcat(c->tags, ",");
    strcat(c->tags, tag);
}
static void ctTagTirar(CtContato* c, const char* tag) {
    char saida[256] = ""; const char* p = c->tags; int lt = (int)strlen(tag);
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        const char* ini = p;
        while (*p && *p != ',') p++;
        const char* fim = p; while (fim > ini && fim[-1] == ' ') fim--;
        int len = (int)(fim - ini);
        if (!len || (len == lt && strncmp(ini, tag, lt) == 0)) continue;
        if (saida[0] && strlen(saida) + 1 < sizeof(saida)) strcat(saida, ",");
        if (strlen(saida) + len < sizeof(saida)) strncat(saida, ini, len);
    }
    snprintf(c->tags, sizeof(c->tags), "%s", saida);
}
static int ctCampoSlot(const CtContato* c, const char* rotulo) {
    for (int k = 0; k < CT_CAMPOS; k++) if (c->cl[k][0] && strcmp(c->cl[k], rotulo) == 0) return k;
    return -1;
}
static void ctCampoPor(CtContato* c, const char* rotulo, const char* valor) {
    int s = ctCampoSlot(c, rotulo);
    if (s < 0) for (int k = 0; k < CT_CAMPOS; k++) if (!c->cl[k][0]) { s = k; break; }
    if (s < 0) { ftAviso("Este contato ja tem 16 campos."); return; }
    snprintf(c->cl[s], 64, "%s", rotulo);
    snprintf(c->cv[s], 128, "%s", valor);
}
static void ctTagRenomear(const char* velho, const char* novo) {
    for (int i = 0; i < ctTotal; i++) if (ctTagTem(&ctC[i], velho)) { ctTagTirar(&ctC[i], velho); ctTagPor(&ctC[i], novo); }
    if (!strcmp(ctFiltro, velho)) snprintf(ctFiltro, sizeof(ctFiltro), "%s", novo);
    ctSalvar();
}
static void ctTagExcluir(const char* tag) {
    for (int i = 0; i < ctTotal; i++) ctTagTirar(&ctC[i], tag);
    if (!strcmp(ctFiltro, tag)) ctFiltro[0] = 0;
    ctSalvar();
}
static void ctCampoRenomear(const char* velho, const char* novo) {
    for (int i = 0; i < ctTotal; i++) for (int k = 0; k < CT_CAMPOS; k++) if (!strcmp(ctC[i].cl[k], velho)) snprintf(ctC[i].cl[k], 64, "%s", novo);
    ctSalvar();
}
static void ctCampoExcluir(const char* rotulo) {
    for (int i = 0; i < ctTotal; i++) for (int k = 0; k < CT_CAMPOS; k++) if (!strcmp(ctC[i].cl[k], rotulo)) { ctC[i].cl[k][0] = 0; ctC[i].cv[k][0] = 0; }
    ctSalvar();
}
static const char* ctValorOrdem(const CtContato* c) {
    if (ctCampoTotal == 0) return "";
    int s = ctCampoSlot(c, ctCampos[0]);
    return s >= 0 ? c->cv[s] : "";
}
static void ctOrdenar(void) {
    ctOrdTotal = 0;
    if (!ctC) return;
    for (int i = 0; i < ctTotal; i++) if (!ctFiltro[0] || ctTagTem(&ctC[i], ctFiltro)) ctOrd[ctOrdTotal++] = i;
    for (int i = 1; i < ctOrdTotal; i++) {
        int x = ctOrd[i], j = i - 1;
        while (j >= 0) {
            const CtContato* a = &ctC[ctOrd[j]]; const CtContato* b = &ctC[x];
            int r;
            if (ctSort == 1) r = a->adicionado < b->adicionado ? 1 : a->adicionado > b->adicionado ? -1 : 0;
            else if (ctSort == 2) { r = (!a->tags[0]) - (!b->tags[0]); if (!r) r = agCmpSemCaixa(a->tags, b->tags); }
            else if (ctSort == 3) { const char* va = ctValorOrdem(a); const char* vb = ctValorOrdem(b); r = (!va[0]) - (!vb[0]); if (!r) r = agCmpSemCaixa(va, vb); }
            else r = 0;
            if (!r) r = agCmpSemCaixa(a->nome, b->nome);
            if (r <= 0) break;
            ctOrd[j + 1] = ctOrd[j]; j--;
        }
        ctOrd[j + 1] = x;
    }
}

// ======================================================================= tela: estado
#define AG_FOCO_CAL 0
#define AG_FOCO_LISTA 1
#define AG_FOCO_FORM 2
static int agFoco = AG_FOCO_CAL;
static int agSelDia = 0, agSelMes = 0, agSelAno = 0;
static int agListaSel = 0;
static bool agMenuAberto = false; static int agMenuSel = 0;
static AgEvento agForm; static int agFormIdx = -1, agCampo = 0, agSub = 0;
static uint64_t agConfirmarAte = 0;
static int agSegurado = 0; static uint32_t agDirAnt = 0;

enum { AGF_TIPO, AGF_NOME, AGF_DESC, AGF_EMAILS, AGF_FONES, AGF_DATA, AGF_HORA, AGF_FIM, AGF_COR, AGF_REP, AGF_REPDIAS, AGF_NOTIF, AGF_SALVAR, AGF_EXCLUIR, AGF_CANCELAR };
static int agCampos(int* lista) {
    int n = 0;
    for (int c = AGF_TIPO; c <= AGF_CANCELAR; c++) {
        if (c == AGF_REPDIAS && agForm.rep != 4) continue;
        if (c == AGF_EXCLUIR && agFormIdx < 0) continue;
        lista[n++] = c;
    }
    return n;
}

static void agIrParaHoje(void) {
    struct tm t; ftDataHora(&t);
    agSelDia = t.tm_mday; agSelMes = t.tm_mon + 1; agSelAno = t.tm_year + 1900;
}
static void agMoverDias(long n) {
    long z = agDia(agSelAno, agSelMes, agSelDia) + n;
    agCivil(z, &agSelAno, &agSelMes, &agSelDia);
    agListaSel = 0;
}
static void agMoverMeses(int n) {
    int m = agSelMes - 1 + n, a = agSelAno;
    while (m < 0) { m += 12; a--; } while (m > 11) { m -= 12; a++; }
    agSelMes = m + 1; agSelAno = a;
    int dm = agDiasNoMes(agSelMes, agSelAno); if (agSelDia > dm) agSelDia = dm;
    agListaSel = 0;
}
static void agNovoEvento(void) {
    memset(&agForm, 0, sizeof(agForm));
    agForm.ano = agSelAno; agForm.mes = agSelMes; agForm.dia = agSelDia;
    struct tm t; ftDataHora(&t);
    agForm.hora = (t.tm_hour + 1) % 24;
    agForm.anoF = agSelAno; agForm.mesF = agSelMes; agForm.diaF = agSelDia;
    agForm.repDias = 1; agForm.cor = 4; agForm.notifMask = 1 << 4;   // azul, aviso 10 min antes
    agFormIdx = -1; agCampo = 0; agSub = 0; agFoco = AG_FOCO_FORM;
}
static void agEditarEvento(int idx) {
    if (idx < 0 || idx >= agTotal) return;
    agForm = agEv[idx]; agFormIdx = idx; agCampo = 0; agSub = 0; agFoco = AG_FOCO_FORM;
}
static void agSalvarForm(void) {
    if (!agForm.nome[0]) { ftAviso("Escreva o nome do evento (X em NOME)."); return; }
    int dm = agDiasNoMes(agForm.mes, agForm.ano); if (agForm.dia > dm) agForm.dia = dm;
    if (agForm.anoF) { int dmf = agDiasNoMes(agForm.mesF, agForm.anoF); if (agForm.diaF > dmf) agForm.diaF = dmf; }
    if (agFormIdx < 0) {
        if (agTotal >= AG_MAX_EVENTOS) { ftAviso("Agenda cheia (300 eventos)."); return; }
        agEv[agTotal++] = agForm;
    }
    else agEv[agFormIdx] = agForm;
    agSalvarEventos();
    agSelDia = agForm.dia; agSelMes = agForm.mes; agSelAno = agForm.ano;
    agFoco = AG_FOCO_LISTA; agListaSel = 0;
    ftAviso(agFormIdx < 0 ? "Evento criado." : "Evento salvo.");
}
static void agExcluirEvento(int idx) {
    if (idx < 0 || idx >= agTotal) return;
    for (int i = idx; i < agTotal - 1; i++) agEv[i] = agEv[i + 1];
    agTotal--;
    agSalvarEventos();
    ftAviso("Evento excluido.");
}
static bool agConfirmar(void) {
    uint64_t agora = agAgoraMs();
    if (agConfirmarAte && agora < agConfirmarAte) { agConfirmarAte = 0; return true; }
    agConfirmarAte = agora + 3000;
    ftAviso("Aperte de novo para confirmar a exclusao.");
    return false;
}

// Contatos: tela
#define CT_VISTA_LISTA 0
#define CT_VISTA_FORM 1
static int ctVista = CT_VISTA_LISTA;
static int ctSel = 0;
static CtContato ctBuf; static int ctEditIdx = -1, ctCampoSel = 0, ctImeCampo = -1;
static int ctGer = 0, ctGerSel = 0, ctGerIdx = -1;   // gerenciador: 0 nenhum, 1 tags, 2 campos
static bool ctMenuAberto = false; static int ctMenuSel = 0;
static uint64_t ctConfirmarAte = 0;
// Linhas do formulário: 0 nome, 1 telefone, 2 e-mails, depois tags, "+ nova tag", campos, "+ novo campo", salvar, excluir, cancelar.
enum { CTL_NOME, CTL_FONE, CTL_EMAILS, CTL_TAG, CTL_NOVA_TAG, CTL_CAMPO, CTL_NOVO_CAMPO, CTL_SALVAR, CTL_EXCLUIR, CTL_CANCELAR };
static int ctLinhas(int* tipo, int* indice) {
    int n = 0;
    tipo[n] = CTL_NOME; indice[n++] = 0; tipo[n] = CTL_FONE; indice[n++] = 0; tipo[n] = CTL_EMAILS; indice[n++] = 0;
    for (int i = 0; i < ctTagTotal; i++) { tipo[n] = CTL_TAG; indice[n++] = i; }
    tipo[n] = CTL_NOVA_TAG; indice[n++] = 0;
    for (int i = 0; i < ctCampoTotal; i++) { tipo[n] = CTL_CAMPO; indice[n++] = i; }
    tipo[n] = CTL_NOVO_CAMPO; indice[n++] = 0;
    tipo[n] = CTL_SALVAR; indice[n++] = 0;
    if (ctEditIdx >= 0) { tipo[n] = CTL_EXCLUIR; indice[n++] = 0; }
    tipo[n] = CTL_CANCELAR; indice[n++] = 0;
    return n;
}
static bool ctConfirmar(void) {
    uint64_t agora = agAgoraMs();
    if (ctConfirmarAte && agora < ctConfirmarAte) { ctConfirmarAte = 0; return true; }
    ctConfirmarAte = agora + 3000;
    ftAviso("Aperte de novo para confirmar a exclusao.");
    return false;
}
static void ctAbrirForm(int idx) {
    if (idx >= 0) ctBuf = ctC[idx]; else { memset(&ctBuf, 0, sizeof(ctBuf)); if (ctFiltro[0]) ctTagPor(&ctBuf, ctFiltro); }
    ctEditIdx = idx; ctCampoSel = 0; ctVista = CT_VISTA_FORM;
}
static void ctSalvarForm(void) {
    if (!ctBuf.nome[0]) { ftAviso("Escreva o nome do contato."); return; }
    if (ctEditIdx < 0) {
        if (ctTotal >= CT_MAX) { ftAviso("Limite de 500 contatos."); return; }
        ctBuf.adicionado = (long long)time(NULL);
        ctC[ctTotal++] = ctBuf;
    }
    else ctC[ctEditIdx] = ctBuf;
    ctSalvar(); ctOrdenar();
    for (int i = 0; i < ctOrdTotal; i++) if (!strcmp(ctC[ctOrd[i]].nome, ctBuf.nome)) { ctSel = i; break; }
    ctVista = CT_VISTA_LISTA;
    ftAviso("Contato salvo.");
}
static void ctExcluir(int idx) {
    if (idx < 0 || idx >= ctTotal) return;
    for (int i = idx; i < ctTotal - 1; i++) ctC[i] = ctC[i + 1];
    ctTotal--; ctSalvar(); ctOrdenar();
    if (ctSel >= ctOrdTotal) ctSel = ctOrdTotal - 1;
    if (ctSel < 0) ctSel = 0;
    ftAviso("Contato excluido.");
}

// ======================================================================= teclado
static bool agImeResultado(int modo, const char* texto) {
    switch (modo) {
    case FT_IME_AG_NOME: agLimparPipe(agForm.nome, texto, sizeof(agForm.nome)); return true;
    case FT_IME_AG_DESC: agLimparPipe(agForm.desc, texto, sizeof(agForm.desc)); return true;
    case FT_IME_AG_EMAILS: agLimparPipe(agForm.emails, texto, sizeof(agForm.emails)); return true;
    case FT_IME_AG_FONES: agLimparPipe(agForm.phones, texto, sizeof(agForm.phones)); return true;
    case FT_IME_AG_REPDIAS: { int n = atoi(texto); if (n < 1) n = 1; if (n > 3650) n = 3650; agForm.repDias = n; return true; }
    case FT_IME_AG_NOVA_AGENDA: agNovaAgenda(texto); return true;
    case FT_IME_AG_RENOMEAR_AGENDA: agLimparPipe(agAgendas[agAtual].nome, texto, 64); agSalvarIndex(); return true;
    case FT_IME_CT_NOME: agLimparPipe(ctBuf.nome, texto, sizeof(ctBuf.nome)); return true;
    case FT_IME_CT_FONE: agLimparPipe(ctBuf.telefone, texto, sizeof(ctBuf.telefone)); return true;
    case FT_IME_CT_EMAILS: agLimparPipe(ctBuf.emails, texto, sizeof(ctBuf.emails)); return true;
    case FT_IME_CT_CAMPO: {
        if (ctImeCampo >= 0 && ctImeCampo < ctCampoTotal) { char v[128]; agLimparPipe(v, texto, sizeof(v)); ctCampoPor(&ctBuf, ctCampos[ctImeCampo], v); }
        return true;
    }
    case FT_IME_CT_NOVA_TAG: case FT_IME_CT_NOVO_CAMPO: {
        bool tag = modo == FT_IME_CT_NOVA_TAG;
        char nome[64]; agLimparPipe(nome, texto, sizeof(nome));
        // A tag é uma palavra por item da lista do PC: vírgula vira espaço.
        if (tag) for (char* q = nome; *q; q++) if (*q == ',') *q = ' ';
        char (*lista)[64] = tag ? ctTags : ctCampos; int* total = tag ? &ctTagTotal : &ctCampoTotal;
        for (int i = 0; i < *total; i++) if (!strcmp(lista[i], nome)) { ftAviso("Ja existe."); return true; }
        if (*total >= CT_CAT) { ftAviso("Limite de 64."); return true; }
        snprintf(lista[(*total)++], 64, "%s", nome);
        ctSalvarCatalogo(tag ? CT_TAGS : CT_CAMPOS_ARQ, lista, *total);
        if (ctVista == CT_VISTA_FORM && tag) ctTagPor(&ctBuf, nome);   // criada no formulário: já marca
        return true;
    }
    case FT_IME_CT_RENOMEAR: {
        bool tag = ctGer == 1;
        char (*lista)[64] = tag ? ctTags : ctCampos; int total = tag ? ctTagTotal : ctCampoTotal;
        if (ctGerIdx < 0 || ctGerIdx >= total) return true;
        char nome[64]; agLimparPipe(nome, texto, sizeof(nome));
        if (tag) for (char* q = nome; *q; q++) if (*q == ',') *q = ' ';
        char velho[64]; snprintf(velho, sizeof(velho), "%s", lista[ctGerIdx]);
        snprintf(lista[ctGerIdx], 64, "%s", nome);
        ctSalvarCatalogo(tag ? CT_TAGS : CT_CAMPOS_ARQ, lista, total);
        if (tag) ctTagRenomear(velho, nome); else ctCampoRenomear(velho, nome);
        ctOrdenar();
        return true;
    }
    }
    return false;
}

// ======================================================================= desenho: agenda
static void agTextoCortado(uint32_t* p, const char* texto, int tam, int x, int y, int largura, uint32_t cor) {
    char buf[300]; snprintf(buf, sizeof(buf), "%s", texto);
    int maxChars = (int)(largura / (tam * 0.56f));
    if (maxChars < 4) maxChars = 4;
    if ((int)strlen(buf) > maxChars) { buf[maxChars - 3] = 0; strcat(buf, "..."); }
    desenharTexto(p, buf, tam, x, y, cor);
}
static void agBorda(uint32_t* p, int x, int y, int w, int h, uint32_t cor, int e) {
    ftCaixa(p, x, y, w, e, cor); ftCaixa(p, x, y + h - e, w, e, cor); ftCaixa(p, x, y, e, h, cor); ftCaixa(p, x + w - e, y, e, h, cor);
}
static const char* agMeses[12] = { "JANEIRO", "FEVEREIRO", "MARCO", "ABRIL", "MAIO", "JUNHO", "JULHO", "AGOSTO", "SETEMBRO", "OUTUBRO", "NOVEMBRO", "DEZEMBRO" };
static void agLinhaEvento(char* s, int tam, const AgEvento* e) {
    bool comFim = !(e->horaF == 0 && e->minutoF == 0) && !(e->diaF == e->dia && e->mesF == e->mes && e->anoF == e->ano && e->horaF * 60 + e->minutoF <= e->hora * 60 + e->minuto);
    if (comFim && (e->diaF != e->dia || e->mesF != e->mes || e->anoF != e->ano) && e->anoF)
        snprintf(s, tam, "%s%02d:%02d - %02d/%02d %02d:%02d  %s", e->tipo ? "(T) " : "", e->hora, e->minuto, e->diaF, e->mesF, e->horaF, e->minutoF, e->nome);
    else if (comFim) snprintf(s, tam, "%s%02d:%02d - %02d:%02d  %s", e->tipo ? "(T) " : "", e->hora, e->minuto, e->horaF, e->minutoF, e->nome);
    else snprintf(s, tam, "%s%02d:%02d - %s", e->tipo ? "(T) " : "", e->hora, e->minuto, e->nome);
}
static void agDesenharBanner(uint32_t* p) {
    // Na barra do topo, no lugar da dica: não cobre o conteúdo nem os formulários.
    if (agBanner[0] && agAgoraMs() < agBannerAte) {
        ftCaixa(p, 640, 8, FT_LARGURA - 660, 70, 0xFFB45309);
        agTextoCortado(p, agBanner, 26, 664, 28, FT_LARGURA - 700, FT_COR_BRANCO);
    }
}
static void agDesenharForm(uint32_t* p) {
    int x0 = 210, y0 = 110, w = 1500, h = 900;
    ftCaixa(p, x0, y0, w, h, 0xFF141B24); agBorda(p, x0, y0, w, h, FT_COR_AZUL, 3);
    char t[160];
    snprintf(t, sizeof(t), "%s - %02d/%02d/%04d", agFormIdx < 0 ? "NOVO EVENTO" : "EDITAR EVENTO", agForm.dia, agForm.mes, agForm.ano);
    desenharTexto(p, t, 32, x0 + 30, y0 + 20, FT_COR_AZUL);
    int campos[20]; int n = agCampos(campos);
    int y = y0 + 80;
    for (int i = 0; i < n; i++) {
        int c = campos[i]; bool sel = i == agCampo;
        int alt = c == AGF_NOTIF ? 92 : 50;
        if (sel) ftCaixa(p, x0 + 14, y - 6, w - 28, alt, FT_COR_CARTAO_SEL);
        uint32_t corRot = sel ? FT_COR_AZUL : FT_COR_CINZA, corVal = FT_COR_BRANCO, corSub = FT_COR_AMARELO;
        int xv = x0 + 330;
        char v[400] = "";
        switch (c) {
        case AGF_TIPO:
            desenharTexto(p, "TIPO:", 24, x0 + 40, y, corRot);
            ftCaixa(p, xv, y - 4, 170, 38, agForm.tipo == 0 ? FT_COR_AZUL : FT_COR_CARTAO); desenharTexto(p, "EVENTO", 22, xv + 40, y + 2, agForm.tipo == 0 ? 0xFF001018 : FT_COR_BRANCO);
            ftCaixa(p, xv + 190, y - 4, 170, 38, agForm.tipo == 1 ? FT_COR_AZUL : FT_COR_CARTAO); desenharTexto(p, "TAREFA", 22, xv + 230, y + 2, agForm.tipo == 1 ? 0xFF001018 : FT_COR_BRANCO);
            break;
        case AGF_NOME: desenharTexto(p, "NOME:", 24, x0 + 40, y, corRot); agTextoCortado(p, agForm.nome[0] ? agForm.nome : "(X para escrever)", 24, xv, y, w - 380, agForm.nome[0] ? corVal : FT_COR_CINZA); break;
        case AGF_DESC: desenharTexto(p, "DESCRICAO:", 24, x0 + 40, y, corRot); agTextoCortado(p, agForm.desc[0] ? agForm.desc : "-", 24, xv, y, w - 380, corVal); break;
        case AGF_EMAILS: desenharTexto(p, "E-MAILS (separados por ;):", 22, x0 + 40, y, corRot); agTextoCortado(p, agForm.emails[0] ? agForm.emails : "-", 22, xv + 40, y, w - 420, corVal); break;
        case AGF_FONES: desenharTexto(p, "TELEFONES (separados por ;):", 22, x0 + 40, y, corRot); agTextoCortado(p, agForm.phones[0] ? agForm.phones : "-", 22, xv + 40, y, w - 420, corVal); break;
        case AGF_DATA: case AGF_HORA: case AGF_FIM: {
            desenharTexto(p, c == AGF_DATA ? "DATA:" : c == AGF_HORA ? "HORARIO:" : "TERMINO (data e hora):", 24, x0 + 40, y, corRot);
            char partes[5][8]; int np;
            if (c == AGF_DATA) { snprintf(partes[0], 8, "%02d", agForm.dia); snprintf(partes[1], 8, "%02d", agForm.mes); snprintf(partes[2], 8, "%04d", agForm.ano); np = 3; }
            else if (c == AGF_HORA) { snprintf(partes[0], 8, "%02d", agForm.hora); snprintf(partes[1], 8, "%02d", agForm.minuto); np = 2; }
            else { snprintf(partes[0], 8, "%02d", agForm.diaF); snprintf(partes[1], 8, "%02d", agForm.mesF); snprintf(partes[2], 8, "%04d", agForm.anoF);
                   snprintf(partes[3], 8, "%02d", agForm.horaF); snprintf(partes[4], 8, "%02d", agForm.minutoF); np = 5; }
            int xx = xv;
            for (int k = 0; k < np; k++) {
                bool ativo = sel && agSub == k;
                int lw = (int)strlen(partes[k]) * 16 + 12;
                if (ativo) ftCaixa(p, xx - 6, y - 4, lw, 38, 0xFF5B4A10);
                desenharTexto(p, partes[k], 28, xx, y - 2, ativo ? corSub : corVal);
                xx += lw;
                const char* sep = (c == AGF_HORA || (c == AGF_FIM && k == 3)) ? ":" : (c == AGF_FIM && k == 2) ? "  " : "/";
                if (k < np - 1) { desenharTexto(p, sep, 28, xx - 4, y - 2, FT_COR_CINZA); xx += 14; }
            }
            break;
        }
        case AGF_COR:
            desenharTexto(p, "COR:", 24, x0 + 40, y, corRot);
            ftCaixa(p, xv, y - 2, 34, 34, agCores[agForm.cor % AG_CORES]);
            snprintf(v, sizeof(v), "<  %s  >", agCorNomes[agForm.cor % AG_CORES]); desenharTexto(p, v, 24, xv + 50, y, corVal);
            for (int k = 0; k < AG_CORES; k++) ftCaixa(p, xv + 420 + k * 42, y + 2, 30, 26, agCores[k]);
            agBorda(p, xv + 420 + (agForm.cor % AG_CORES) * 42 - 4, y - 2, 38, 34, FT_COR_BRANCO, 2);
            break;
        case AGF_REP: desenharTexto(p, "REPETIR:", 24, x0 + 40, y, corRot); snprintf(v, sizeof(v), "<  %s  >", agRepNomes[agForm.rep % AG_REP]); desenharTexto(p, v, 24, xv, y, corVal); break;
        case AGF_REPDIAS: desenharTexto(p, "A CADA:", 24, x0 + 40, y, corRot); snprintf(v, sizeof(v), "<  %d dia(s)  >   (X digita)", agForm.repDias); desenharTexto(p, v, 24, xv, y, corVal); break;
        case AGF_NOTIF:
            desenharTexto(p, "LEMBRAR:", 24, x0 + 40, y, corRot);
            for (int k = 0; k < AG_NOTIF; k++) {
                int xx = xv + (k % 3) * 360, yy = y + (k / 3) * 42;
                bool on = agForm.notifMask & (1 << k), ativo = sel && agSub == k;
                if (ativo) ftCaixa(p, xx - 8, yy - 4, 340, 38, 0xFF5B4A10);
                snprintf(v, sizeof(v), "%s %s", on ? "[X]" : "[  ]", agNotifNomes[k]);
                desenharTexto(p, v, 22, xx, yy, on ? FT_COR_VERDE : (ativo ? corSub : FT_COR_BRANCO));
            }
            break;
        case AGF_SALVAR: case AGF_EXCLUIR: case AGF_CANCELAR: {
            const char* r = c == AGF_SALVAR ? "[ SALVAR ]" : c == AGF_EXCLUIR ? "[ EXCLUIR EVENTO ]" : "[ CANCELAR ]";
            desenharTexto(p, r, 26, x0 + 40, y, c == AGF_EXCLUIR ? FT_COR_VERMELHO : (c == AGF_SALVAR ? FT_COR_VERDE : FT_COR_BRANCO));
            break;
        }
        }
        y += alt;
    }
    int atual = campos[agCampo < n ? agCampo : n - 1];
    const char* dica = (atual == AGF_DATA || atual == AGF_HORA || atual == AGF_FIM)
        ? "Esquerda/direita escolhe a parte   X ou R1 aumenta   Quadrado ou L1 diminui   Cima/baixo outro campo   R2 salvar   Bolinha cancelar"
        : atual == AGF_NOTIF ? "Esquerda/direita escolhe o aviso   X marca/desmarca   Cima/baixo outro campo   R2 salvar   Bolinha cancelar"
        : "Cima/baixo campo   Esquerda/direita muda   X editar/marcar   Triangulo limpa o texto   R2 salvar   Bolinha cancelar";
    desenharTexto(p, dica, 20, x0 + 30, y0 + h - 40, FT_COR_CINZA);
}
static void agDesenhar(uint32_t* p) {
    agGarantir();
    ftFundo(p);
    ftTopo(p, "AGENDA", "Eventos, tarefas e lembretes");
    if (!agEv) { ftTextoCentral(p, "Sem memoria para a agenda.", 30, 400, FT_COR_VERMELHO); return; }
    if (!agSelAno) agIrParaHoje();
    // Seletor de agenda
    char t[200];
    snprintf(t, sizeof(t), "AGENDA:   <  %s  >      (%d de %d)   L1/R1 troca", agAgendas[agAtual].nome, agAtual + 1, agAgendasTotal);
    desenharTexto(p, t, 24, 60, 112, FT_COR_BRANCO);
    // Calendário
    int cx = 50, cy = 160, cw = 900, ch = 780;
    ftCaixa(p, cx, cy, cw, ch, 0xFF161E28); agBorda(p, cx, cy, cw, ch, agFoco == AG_FOCO_CAL ? FT_COR_AZUL : 0xFF2A3644, 2);
    snprintf(t, sizeof(t), "<   %s %d   >", agMeses[agSelMes - 1], agSelAno);
    int tw = (int)(strlen(t) * 30 * 0.56f);
    desenharTexto(p, t, 30, cx + (cw - tw) / 2, cy + 16, FT_COR_AZUL);
    desenharTexto(p, "L2", 20, cx + 20, cy + 22, FT_COR_CINZA); desenharTexto(p, "R2", 20, cx + cw - 50, cy + 22, FT_COR_CINZA);
    static const char* sem[7] = { "DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SAB" };
    int cel = cw / 7;
    for (int c = 0; c < 7; c++) desenharTexto(p, sem[c], 20, cx + c * cel + cel / 2 - 20, cy + 70, FT_COR_CINZA);
    struct tm hoje; ftDataHora(&hoje);
    int primeiro = agDiaSemana(agDia(agSelAno, agSelMes, 1)), dm = agDiasNoMes(agSelMes, agSelAno);
    int altCel = (ch - 120) / 6;
    for (int d = 1; d <= dm; d++) {
        int pos = primeiro + d - 1, r = pos / 7, c = pos % 7;
        int x = cx + c * cel, y = cy + 108 + r * altCel;
        bool selD = d == agSelDia, ehHoje = d == hoje.tm_mday && agSelMes == hoje.tm_mon + 1 && agSelAno == hoje.tm_year + 1900;
        if (selD) ftCaixa(p, x + 4, y + 2, cel - 8, altCel - 6, agFoco == AG_FOCO_CAL ? FT_COR_AZUL : 0xFF1F4E6B);
        else if (ehHoje) agBorda(p, x + 4, y + 2, cel - 8, altCel - 6, FT_COR_AZUL, 3);
        char num[8]; snprintf(num, sizeof(num), "%d", d);
        desenharTexto(p, num, 28, x + 14, y + 10, selD && agFoco == AG_FOCO_CAL ? 0xFF001018 : FT_COR_BRANCO);
        int lista[8]; int n = agEventosDoDia(d, agSelMes, agSelAno, lista, 8);
        for (int k = 0; k < n && k < 5; k++) ftCaixa(p, x + 14 + k * 20, y + altCel - 26, 14, 14, agCores[agEv[lista[k]].cor % AG_CORES]);
        if (n > 5) desenharTexto(p, "+", 18, x + 14 + 5 * 20, y + altCel - 32, FT_COR_CINZA);
    }
    // Lista do dia
    int lx = 990, ly = 160, lw = 880, lh = 780;
    ftCaixa(p, lx, ly, lw, lh, 0xFF141A22); agBorda(p, lx, ly, lw, lh, agFoco == AG_FOCO_LISTA ? FT_COR_AZUL : 0xFF2A3644, 2);
    snprintf(t, sizeof(t), "TAREFAS / EVENTOS - %02d/%02d/%04d", agSelDia, agSelMes, agSelAno);
    desenharTexto(p, t, 26, lx + 20, ly + 18, FT_COR_AZUL);
    int lista[64]; int n = agEventosDoDia(agSelDia, agSelMes, agSelAno, lista, 64);
    if (agListaSel >= n) agListaSel = n ? n - 1 : 0;
    int ini = agListaSel > 8 ? agListaSel - 8 : 0;
    for (int i = ini; i < n && i < ini + 10; i++) {
        AgEvento* e = &agEv[lista[i]];
        int y = ly + 70 + (i - ini) * 68;
        bool sel = agFoco == AG_FOCO_LISTA && i == agListaSel;
        if (sel) ftCaixa(p, lx + 10, y - 6, lw - 20, 62, FT_COR_CARTAO_SEL);
        ftCaixa(p, lx + 22, y + 4, 16, 16, agCores[e->cor % AG_CORES]);
        char s[300]; agLinhaEvento(s, sizeof(s), e);
        agTextoCortado(p, s, 24, lx + 50, y, lw - 80, sel ? FT_COR_AMARELO : FT_COR_BRANCO);
        char d2[300] = "";
        if (e->rep) snprintf(d2, sizeof(d2), "%s%s", agRepNomes[e->rep], e->desc[0] ? "  -  " : "");
        strncat(d2, e->desc, sizeof(d2) - strlen(d2) - 1);
        if (e->notifMask) strncat(d2, "   (lembrete)", sizeof(d2) - strlen(d2) - 1);
        agTextoCortado(p, d2, 18, lx + 50, y + 32, lw - 80, FT_COR_CINZA);
    }
    if (!n) desenharTexto(p, "Nenhum evento neste dia. Quadrado cria um novo.", 22, lx + 30, ly + 80, 0xFF64748B);
    // Menu da agenda
    if (agMenuAberto) {
        static const char* itens[] = { "Ir para hoje", "Novo evento neste dia", "Nova agenda", "Renomear esta agenda", "Excluir esta agenda" };
        int mw = 520, mh = 70 + 5 * 50, mx = (FT_LARGURA - mw) / 2, my = 300;
        ftCaixa(p, mx, my, mw, mh, 0xFF1E2833); agBorda(p, mx, my, mw, mh, FT_COR_AZUL, 3);
        desenharTexto(p, "AGENDA", 26, mx + 24, my + 16, FT_COR_AZUL);
        for (int i = 0; i < 5; i++) {
            int y = my + 64 + i * 50;
            if (i == agMenuSel) ftCaixa(p, mx + 10, y - 6, mw - 20, 44, FT_COR_CARTAO_SEL);
            desenharTexto(p, itens[i], 24, mx + 30, y, i == agMenuSel ? FT_COR_AMARELO : (i == 4 ? FT_COR_VERMELHO : FT_COR_BRANCO));
        }
    }
    if (agFoco == AG_FOCO_FORM) agDesenharForm(p);
    const char* rod = agFoco == AG_FOCO_CAL ? "Direcional muda o dia   L2/R2 mes   X ver o dia   Quadrado novo evento   Triangulo menu   Bolinha volta"
                    : agFoco == AG_FOCO_LISTA ? "Cima/baixo escolhe   X editar   Quadrado novo   Triangulo excluir   Bolinha volta ao calendario"
                    : "Formulario do evento";
    ftRodape(p, rod);
    agDesenharBanner(p);
    if (msgTimer > 0) desenharTexto(p, msgStatus, 22, 1000, FT_ALTURA - 42, FT_COR_AMARELO);
}

// ======================================================================= desenho: contatos
static void ctDesenharGer(uint32_t* p) {
    bool tag = ctGer == 1;
    char (*lista)[64] = tag ? ctTags : ctCampos; int total = tag ? ctTagTotal : ctCampoTotal;
    int mw = 900, linhas = total + 1 < 14 ? total + 1 : 14, mh = 120 + linhas * 50, mx = (FT_LARGURA - mw) / 2, my = (FT_ALTURA - mh) / 2;
    ftCaixa(p, mx, my, mw, mh, 0xFF1E2833); agBorda(p, mx, my, mw, mh, FT_COR_AZUL, 3);
    desenharTexto(p, tag ? "GERENCIAR TAGS" : "GERENCIAR CAMPOS", 30, mx + 24, my + 16, FT_COR_AZUL);
    int ini = ctGerSel > 12 ? ctGerSel - 12 : 0;
    for (int i = ini; i <= total && i < ini + 14; i++) {
        int y = my + 70 + (i - ini) * 50;
        if (i == ctGerSel) ftCaixa(p, mx + 10, y - 6, mw - 20, 44, FT_COR_CARTAO_SEL);
        if (i == total) desenharTexto(p, tag ? "+ NOVA TAG" : "+ NOVO CAMPO", 24, mx + 30, y, FT_COR_VERDE);
        else {
            int uso = 0;
            for (int k = 0; k < ctTotal; k++) uso += tag ? ctTagTem(&ctC[k], lista[i]) : (ctCampoSlot(&ctC[k], lista[i]) >= 0);
            char s[120]; snprintf(s, sizeof(s), "%s   (%d contato%s)", lista[i], uso, uso == 1 ? "" : "s");
            desenharTexto(p, s, 24, mx + 30, y, i == ctGerSel ? FT_COR_AMARELO : FT_COR_BRANCO);
        }
    }
    desenharTexto(p, "X renomear / criar   Triangulo excluir   Bolinha fecha", 20, mx + 24, my + mh - 40, FT_COR_CINZA);
}
static void ctDesenharForm(uint32_t* p) {
    int tipo[200], idx[200]; int n = ctLinhas(tipo, idx);
    if (ctCampoSel >= n) ctCampoSel = n - 1;
    ftCaixa(p, 160, 100, 1600, 900, 0xFF141B24); agBorda(p, 160, 100, 1600, 900, FT_COR_AZUL, 3);
    desenharTexto(p, ctEditIdx < 0 ? "NOVO CONTATO" : "EDITAR CONTATO", 32, 190, 120, FT_COR_AZUL);
    int visiveis = 15, ini = ctCampoSel > visiveis - 3 ? ctCampoSel - (visiveis - 3) : 0;
    if (ini > n - visiveis) ini = n - visiveis; if (ini < 0) ini = 0;
    int y = 180; int ultimoTipo = -1;
    for (int i = ini; i < n && i < ini + visiveis; i++) {
        int t = tipo[i]; bool sel = i == ctCampoSel;
        if ((t == CTL_TAG || t == CTL_NOVA_TAG) && ultimoTipo != CTL_TAG && ultimoTipo != CTL_NOVA_TAG) { desenharTexto(p, "TAGS  (X marca/desmarca)", 22, 190, y + 6, FT_COR_AZUL); y += 40; }
        if ((t == CTL_CAMPO || t == CTL_NOVO_CAMPO) && ultimoTipo != CTL_CAMPO && ultimoTipo != CTL_NOVO_CAMPO) { desenharTexto(p, "CAMPOS PERSONALIZADOS  (X digita o valor)", 22, 190, y + 6, FT_COR_AZUL); y += 40; }
        ultimoTipo = t;
        if (sel) ftCaixa(p, 180, y - 4, 1560, 46, FT_COR_CARTAO_SEL);
        char s[400];
        uint32_t cr = sel ? FT_COR_AZUL : FT_COR_CINZA;
        switch (t) {
        case CTL_NOME: desenharTexto(p, "Nome:", 24, 210, y + 4, cr); agTextoCortado(p, ctBuf.nome[0] ? ctBuf.nome : "(X para escrever)", 24, 480, y + 4, 1220, ctBuf.nome[0] ? FT_COR_BRANCO : FT_COR_CINZA); break;
        case CTL_FONE: desenharTexto(p, "Telefone:", 24, 210, y + 4, cr); agTextoCortado(p, ctBuf.telefone[0] ? ctBuf.telefone : "-", 24, 480, y + 4, 1220, FT_COR_BRANCO); break;
        case CTL_EMAILS: desenharTexto(p, "E-mails:", 24, 210, y + 4, cr); agTextoCortado(p, ctBuf.emails[0] ? ctBuf.emails : "-", 24, 480, y + 4, 1220, FT_COR_BRANCO); break;
        case CTL_TAG: { bool on = ctTagTem(&ctBuf, ctTags[idx[i]]); snprintf(s, sizeof(s), "%s  %s", on ? "[X]" : "[  ]", ctTags[idx[i]]); desenharTexto(p, s, 24, 210, y + 4, on ? FT_COR_VERDE : FT_COR_BRANCO); break; }
        case CTL_NOVA_TAG: desenharTexto(p, "+ nova tag", 22, 210, y + 6, FT_COR_VERDE); break;
        case CTL_CAMPO: { int sl = ctCampoSlot(&ctBuf, ctCampos[idx[i]]);
            desenharTexto(p, ctCampos[idx[i]], 24, 210, y + 4, cr);
            agTextoCortado(p, sl >= 0 && ctBuf.cv[sl][0] ? ctBuf.cv[sl] : "-", 24, 640, y + 4, 1060, FT_COR_BRANCO); break; }
        case CTL_NOVO_CAMPO: desenharTexto(p, "+ novo campo", 22, 210, y + 6, FT_COR_VERDE); break;
        case CTL_SALVAR: desenharTexto(p, "[ SALVAR ]", 26, 210, y + 4, FT_COR_VERDE); break;
        case CTL_EXCLUIR: desenharTexto(p, "[ EXCLUIR CONTATO ]", 26, 210, y + 4, FT_COR_VERMELHO); break;
        case CTL_CANCELAR: desenharTexto(p, "[ CANCELAR ]", 26, 210, y + 4, FT_COR_BRANCO); break;
        }
        y += 50;
    }
    desenharTexto(p, "Cima/baixo escolhe   X editar/marcar   Triangulo limpa o campo   R2 salvar   Bolinha cancelar", 20, 190, 960, FT_COR_CINZA);
}
static void ctDesenhar(uint32_t* p) {
    ftFundo(p);
    ftTopo(p, "CONTATOS", "Tags, campos personalizados e ordem");
    if (!ctC) { ftTextoCentral(p, "Sem memoria para os contatos.", 30, 400, FT_COR_VERMELHO); return; }
    char t[220];
    snprintf(t, sizeof(t), "Ordenar: %s (R2)      Filtrar por tag: %s (L1/R1)      %d contato%s", ctSortNomes[ctSort], ctFiltro[0] ? ctFiltro : "todas",
             ctOrdTotal, ctOrdTotal == 1 ? "" : "s");
    desenharTexto(p, t, 22, 60, 112, FT_COR_BRANCO);
    if (ctSel >= ctOrdTotal) ctSel = ctOrdTotal ? ctOrdTotal - 1 : 0;
    int ini = ctSel > 9 ? ctSel - 9 : 0;
    for (int i = ini; i < ctOrdTotal && i < ini + 11; i++) {
        CtContato* c = &ctC[ctOrd[i]];
        int y = 160 + (i - ini) * 76;
        bool sel = i == ctSel;
        ftCaixa(p, 50, y, 1820, 70, sel ? FT_COR_CARTAO_SEL : FT_COR_CARTAO);
        if (sel) ftCaixa(p, 50, y, 6, 70, FT_COR_AZUL);
        agTextoCortado(p, c->nome[0] ? c->nome : "(sem nome)", 26, 80, y + 8, 760, sel ? FT_COR_AMARELO : FT_COR_BRANCO);
        agTextoCortado(p, c->telefone, 20, 80, y + 42, 420, FT_COR_CINZA);
        agTextoCortado(p, c->emails, 18, 520, y + 44, 420, 0xFF7F8C99);
        agTextoCortado(p, c->tags, 20, 960, y + 10, 560, 0xFF66CCFF);
        const char* v = ctValorOrdem(c);
        if (ctSort == 3 && v[0]) { char s[160]; snprintf(s, sizeof(s), "%s: %s", ctCampos[0], v); agTextoCortado(p, s, 18, 960, y + 42, 560, FT_COR_CINZA); }
        if (c->adicionado) {
            time_t a = (time_t)c->adicionado; struct tm* tm = localtime(&a);
            if (tm) { char d[64]; snprintf(d, sizeof(d), "Adic: %02d/%02d/%02d %02d:%02d", tm->tm_mday, tm->tm_mon + 1, tm->tm_year % 100, tm->tm_hour, tm->tm_min); desenharTexto(p, d, 16, 1580, y + 44, 0xFF6B7785); }
        }
    }
    if (!ctOrdTotal) ftTextoCentral(p, ctTotal ? "Nenhum contato com esta tag." : "Nenhum contato. Quadrado cria um novo.", 28, 420, FT_COR_CINZA);
    if (ctMenuAberto) {
        static const char* itens[] = { "Novo contato", "Gerenciar tags", "Gerenciar campos", "Mudar a ordem", "Limpar o filtro", "Excluir contato selecionado" };
        int mw = 560, mh = 70 + 6 * 50, mx = (FT_LARGURA - mw) / 2, my = 280;
        ftCaixa(p, mx, my, mw, mh, 0xFF1E2833); agBorda(p, mx, my, mw, mh, FT_COR_AZUL, 3);
        desenharTexto(p, "CONTATOS", 26, mx + 24, my + 16, FT_COR_AZUL);
        for (int i = 0; i < 6; i++) {
            int y = my + 64 + i * 50;
            if (i == ctMenuSel) ftCaixa(p, mx + 10, y - 6, mw - 20, 44, FT_COR_CARTAO_SEL);
            desenharTexto(p, itens[i], 24, mx + 30, y, i == ctMenuSel ? FT_COR_AMARELO : (i == 5 ? FT_COR_VERMELHO : FT_COR_BRANCO));
        }
    }
    if (ctVista == CT_VISTA_FORM) ctDesenharForm(p);
    if (ctGer) ctDesenharGer(p);
    ftRodape(p, ctVista == CT_VISTA_LISTA ? "Cima/baixo escolhe   X abrir   Quadrado novo   Triangulo menu   L1/R1 filtro   R2 ordem   Bolinha volta" : "Formulario do contato");
    agDesenharBanner(p);
    if (msgTimer > 0) desenharTexto(p, msgStatus, 22, 1100, FT_ALTURA - 42, FT_COR_AMARELO);
}

// ======================================================================= controles
static uint32_t agSetas(uint32_t botoes, uint32_t novo) {
    const uint32_t D = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
    uint32_t dir = botoes & D;
    bool rep = false;
    if (dir && dir == agDirAnt) { agSegurado++; rep = agSegurado > 18 && agSegurado % 4 == 0; } else agSegurado = 0;
    agDirAnt = dir;
    return (novo | (rep ? dir : 0)) & D;
}
static void agAjustarCampo(int c, int delta) {
    AgEvento* f = &agForm;
    if (c == AGF_TIPO) f->tipo = !f->tipo;
    else if (c == AGF_COR) f->cor = (f->cor + delta + AG_CORES) % AG_CORES;
    else if (c == AGF_REP) f->rep = (f->rep + delta + AG_REP) % AG_REP;
    else if (c == AGF_REPDIAS) { f->repDias += delta; if (f->repDias < 1) f->repDias = 1; }
    else if (c == AGF_DATA) {
        if (agSub == 0) { long z = agDia(f->ano, f->mes, f->dia) + delta; agCivil(z, &f->ano, &f->mes, &f->dia); }
        else if (agSub == 1) { f->mes += delta; if (f->mes < 1) { f->mes = 12; f->ano--; } if (f->mes > 12) { f->mes = 1; f->ano++; } }
        else f->ano += delta;
        int dm = agDiasNoMes(f->mes, f->ano); if (f->dia > dm) f->dia = dm;
    }
    else if (c == AGF_HORA) {
        if (agSub == 0) f->hora = (f->hora + delta + 24) % 24; else f->minuto = (f->minuto + delta * 5 + 60) % 60;
    }
    else if (c == AGF_FIM) {
        if (!f->anoF) { f->anoF = f->ano; f->mesF = f->mes; f->diaF = f->dia; }
        if (agSub == 0) { long z = agDia(f->anoF, f->mesF, f->diaF) + delta; agCivil(z, &f->anoF, &f->mesF, &f->diaF); }
        else if (agSub == 1) { f->mesF += delta; if (f->mesF < 1) { f->mesF = 12; f->anoF--; } if (f->mesF > 12) { f->mesF = 1; f->anoF++; } }
        else if (agSub == 2) f->anoF += delta;
        else if (agSub == 3) f->horaF = (f->horaF + delta + 24) % 24;
        else f->minutoF = (f->minutoF + delta * 5 + 60) % 60;
        int dm = agDiasNoMes(f->mesF, f->anoF); if (f->diaF > dm) f->diaF = dm;
    }
}
static int agSubTotal(int c) { return c == AGF_DATA ? 3 : c == AGF_HORA ? 2 : c == AGF_FIM ? 5 : c == AGF_NOTIF ? AG_NOTIF : 0; }

static void agControlesForm(uint32_t botoes, uint32_t novo) {
    int campos[20]; int n = agCampos(campos);
    if (agCampo >= n) agCampo = n - 1;
    int c = campos[agCampo];
    uint32_t s = agSetas(botoes, novo);
    if (novo & ORBIS_PAD_BUTTON_CIRCLE) { agFoco = AG_FOCO_LISTA; return; }
    if (novo & ORBIS_PAD_BUTTON_R2) { agSalvarForm(); return; }
    if (s & ORBIS_PAD_BUTTON_UP) { agCampo = (agCampo + n - 1) % n; agSub = 0; }
    if (s & ORBIS_PAD_BUTTON_DOWN) { agCampo = (agCampo + 1) % n; agSub = 0; }
    c = campos[agCampo];
    int sub = agSubTotal(c);
    bool temSub = sub > 0 && c != AGF_NOTIF;
    // Data/hora: esquerda/direita escolhe a parte, cima/baixo... já usados para trocar de campo; L1/R1 ajustam.
    if (temSub) {
        if (s & ORBIS_PAD_BUTTON_LEFT) agSub = (agSub + sub - 1) % sub;
        if (s & ORBIS_PAD_BUTTON_RIGHT) agSub = (agSub + 1) % sub;
        if (novo & ORBIS_PAD_BUTTON_L1) agAjustarCampo(c, -1);
        if (novo & ORBIS_PAD_BUTTON_R1) agAjustarCampo(c, 1);
        if (novo & ORBIS_PAD_BUTTON_CROSS) agAjustarCampo(c, 1);
        if (novo & ORBIS_PAD_BUTTON_SQUARE) agAjustarCampo(c, -1);
    }
    else if (c == AGF_NOTIF) {
        if (s & ORBIS_PAD_BUTTON_LEFT) agSub = (agSub + AG_NOTIF - 1) % AG_NOTIF;
        if (s & ORBIS_PAD_BUTTON_RIGHT) agSub = (agSub + 1) % AG_NOTIF;
        if (novo & ORBIS_PAD_BUTTON_CROSS) agForm.notifMask ^= 1 << agSub;
    }
    else {
        if (s & ORBIS_PAD_BUTTON_LEFT) agAjustarCampo(c, -1);
        if (s & ORBIS_PAD_BUTTON_RIGHT) agAjustarCampo(c, 1);
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            switch (c) {
            case AGF_TIPO: case AGF_COR: case AGF_REP: agAjustarCampo(c, 1); break;
            case AGF_NOME: ftImeAbrir(FT_IME_AG_NOME, "Nome do evento", agForm.nome, 120); break;
            case AGF_DESC: ftImeAbrir(FT_IME_AG_DESC, "Descricao", agForm.desc, 250); break;
            case AGF_EMAILS: ftImeAbrir(FT_IME_AG_EMAILS, "E-mails (separados por ;)", agForm.emails, 250); break;
            case AGF_FONES: ftImeAbrir(FT_IME_AG_FONES, "Telefones (separados por ;)", agForm.phones, 250); break;
            case AGF_REPDIAS: { char v[16]; snprintf(v, sizeof(v), "%d", agForm.repDias); ftImeAbrir(FT_IME_AG_REPDIAS, "Repetir a cada quantos dias", v, 5); break; }
            case AGF_SALVAR: agSalvarForm(); break;
            case AGF_EXCLUIR: if (agConfirmar()) { agExcluirEvento(agFormIdx); agFoco = AG_FOCO_LISTA; } break;
            case AGF_CANCELAR: agFoco = AG_FOCO_LISTA; break;
            }
        }
        if (novo & ORBIS_PAD_BUTTON_TRIANGLE) {
            if (c == AGF_DESC) agForm.desc[0] = 0; else if (c == AGF_EMAILS) agForm.emails[0] = 0; else if (c == AGF_FONES) agForm.phones[0] = 0;
        }
    }
}

// Devolve true quando a Bolinha deve sair da agenda.
static bool agControles(uint32_t botoes, uint32_t novo) {
    agGarantir();
    if (!agEv) return (novo & ORBIS_PAD_BUTTON_CIRCLE) != 0;
    if (!agSelAno) agIrParaHoje();
    if (agFoco == AG_FOCO_FORM) { agControlesForm(botoes, novo); return false; }
    uint32_t s = agSetas(botoes, novo);
    if (agMenuAberto) {
        if (s & ORBIS_PAD_BUTTON_UP) agMenuSel = (agMenuSel + 4) % 5;
        if (s & ORBIS_PAD_BUTTON_DOWN) agMenuSel = (agMenuSel + 1) % 5;
        if (novo & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) agMenuAberto = false;
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            agMenuAberto = false;
            if (agMenuSel == 0) agIrParaHoje();
            else if (agMenuSel == 1) agNovoEvento();
            else if (agMenuSel == 2) ftImeAbrir(FT_IME_AG_NOVA_AGENDA, "Nome da nova agenda", "", 60);
            else if (agMenuSel == 3) ftImeAbrir(FT_IME_AG_RENOMEAR_AGENDA, "Novo nome da agenda", agAgendas[agAtual].nome, 60);
            else if (agConfirmar()) agExcluirAgenda();
            else agMenuAberto = true;   // primeiro toque só pede confirmação
        }
        return false;
    }
    if (novo & ORBIS_PAD_BUTTON_L1) agTrocar((agAtual + agAgendasTotal - 1) % agAgendasTotal);
    if (novo & ORBIS_PAD_BUTTON_R1) agTrocar((agAtual + 1) % agAgendasTotal);
    if (novo & ORBIS_PAD_BUTTON_L2) agMoverMeses(-1);
    if (novo & ORBIS_PAD_BUTTON_R2) agMoverMeses(1);
    if (novo & ORBIS_PAD_BUTTON_SQUARE) { agNovoEvento(); return false; }
    int lista[64]; int n = agEventosDoDia(agSelDia, agSelMes, agSelAno, lista, 64);
    if (agFoco == AG_FOCO_CAL) {
        if (s & ORBIS_PAD_BUTTON_LEFT) agMoverDias(-1);
        if (s & ORBIS_PAD_BUTTON_RIGHT) agMoverDias(1);
        if (s & ORBIS_PAD_BUTTON_UP) agMoverDias(-7);
        if (s & ORBIS_PAD_BUTTON_DOWN) agMoverDias(7);
        if (novo & ORBIS_PAD_BUTTON_CROSS) { if (n) { agFoco = AG_FOCO_LISTA; agListaSel = 0; } else agNovoEvento(); }
        if (novo & ORBIS_PAD_BUTTON_TRIANGLE) { agMenuAberto = true; agMenuSel = 0; }
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) return true;
        return false;
    }
    // lista do dia
    if (s & ORBIS_PAD_BUTTON_UP) agListaSel = n ? (agListaSel + n - 1) % n : 0;
    if (s & ORBIS_PAD_BUTTON_DOWN) agListaSel = n ? (agListaSel + 1) % n : 0;
    if ((novo & ORBIS_PAD_BUTTON_CROSS) && n) agEditarEvento(lista[agListaSel]);
    if ((novo & ORBIS_PAD_BUTTON_TRIANGLE) && n && agConfirmar()) { agExcluirEvento(lista[agListaSel]); if (agListaSel) agListaSel--; }
    if ((novo & ORBIS_PAD_BUTTON_CIRCLE) || !n) agFoco = AG_FOCO_CAL;
    return false;
}

static bool ctControles(uint32_t botoes, uint32_t novo) {
    if (!ctC) return (novo & ORBIS_PAD_BUTTON_CIRCLE) != 0;
    uint32_t s = agSetas(botoes, novo);
    if (ctGer) {
        bool tag = ctGer == 1;
        char (*lista)[64] = tag ? ctTags : ctCampos; int* total = tag ? &ctTagTotal : &ctCampoTotal;
        int n = *total + 1;
        if (s & ORBIS_PAD_BUTTON_UP) ctGerSel = (ctGerSel + n - 1) % n;
        if (s & ORBIS_PAD_BUTTON_DOWN) ctGerSel = (ctGerSel + 1) % n;
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ctGer = 0; return false; }
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            if (ctGerSel == *total) ftImeAbrir(tag ? FT_IME_CT_NOVA_TAG : FT_IME_CT_NOVO_CAMPO, tag ? "Nome da nova tag" : "Nome do novo campo", "", 60);
            else { ctGerIdx = ctGerSel; ftImeAbrir(FT_IME_CT_RENOMEAR, tag ? "Renomear tag" : "Renomear campo", lista[ctGerSel], 60); }
        }
        if ((novo & ORBIS_PAD_BUTTON_TRIANGLE) && ctGerSel < *total && ctConfirmar()) {
            char nome[64]; snprintf(nome, sizeof(nome), "%s", lista[ctGerSel]);
            for (int i = ctGerSel; i < *total - 1; i++) memcpy(lista[i], lista[i + 1], 64);
            (*total)--;
            ctSalvarCatalogo(tag ? CT_TAGS : CT_CAMPOS_ARQ, lista, *total);
            if (tag) { ctTagExcluir(nome); ctTagTirar(&ctBuf, nome); } else { ctCampoExcluir(nome); int sl = ctCampoSlot(&ctBuf, nome); if (sl >= 0) { ctBuf.cl[sl][0] = 0; ctBuf.cv[sl][0] = 0; } }
            ctOrdenar();
            if (ctGerSel > *total) ctGerSel = *total;
            ftAviso(tag ? "Tag excluida de todos os contatos." : "Campo excluido de todos os contatos.");
        }
        return false;
    }
    if (ctVista == CT_VISTA_FORM) {
        int tipo[200], idx[200]; int n = ctLinhas(tipo, idx);
        if (s & ORBIS_PAD_BUTTON_UP) ctCampoSel = (ctCampoSel + n - 1) % n;
        if (s & ORBIS_PAD_BUTTON_DOWN) ctCampoSel = (ctCampoSel + 1) % n;
        if (ctCampoSel >= n) ctCampoSel = n - 1;
        if (novo & ORBIS_PAD_BUTTON_CIRCLE) { ctVista = CT_VISTA_LISTA; return false; }
        if (novo & ORBIS_PAD_BUTTON_R2) { ctSalvarForm(); return false; }
        int t = tipo[ctCampoSel], k = idx[ctCampoSel];
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            switch (t) {
            case CTL_NOME: ftImeAbrir(FT_IME_CT_NOME, "Nome do contato", ctBuf.nome, 120); break;
            case CTL_FONE: ftImeAbrir(FT_IME_CT_FONE, "Telefone", ctBuf.telefone, 60); break;
            case CTL_EMAILS: ftImeAbrir(FT_IME_CT_EMAILS, "E-mails (separados por ,)", ctBuf.emails, 250); break;
            case CTL_TAG: if (ctTagTem(&ctBuf, ctTags[k])) ctTagTirar(&ctBuf, ctTags[k]); else ctTagPor(&ctBuf, ctTags[k]); break;
            case CTL_NOVA_TAG: ftImeAbrir(FT_IME_CT_NOVA_TAG, "Nome da nova tag", "", 60); break;
            case CTL_CAMPO: { int sl = ctCampoSlot(&ctBuf, ctCampos[k]); ctImeCampo = k; ftImeAbrir(FT_IME_CT_CAMPO, ctCampos[k], sl >= 0 ? ctBuf.cv[sl] : "", 120); break; }
            case CTL_NOVO_CAMPO: ftImeAbrir(FT_IME_CT_NOVO_CAMPO, "Nome do novo campo (ex.: Aniversario)", "", 60); break;
            case CTL_SALVAR: ctSalvarForm(); break;
            case CTL_EXCLUIR: if (ctConfirmar()) { ctExcluir(ctEditIdx); ctVista = CT_VISTA_LISTA; } break;
            case CTL_CANCELAR: ctVista = CT_VISTA_LISTA; break;
            }
        }
        if (novo & ORBIS_PAD_BUTTON_TRIANGLE) {
            if (t == CTL_FONE) ctBuf.telefone[0] = 0;
            else if (t == CTL_EMAILS) ctBuf.emails[0] = 0;
            else if (t == CTL_CAMPO) { int sl = ctCampoSlot(&ctBuf, ctCampos[k]); if (sl >= 0) { ctBuf.cl[sl][0] = 0; ctBuf.cv[sl][0] = 0; } }
        }
        return false;
    }
    if (ctMenuAberto) {
        if (s & ORBIS_PAD_BUTTON_UP) ctMenuSel = (ctMenuSel + 5) % 6;
        if (s & ORBIS_PAD_BUTTON_DOWN) ctMenuSel = (ctMenuSel + 1) % 6;
        if (novo & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE)) ctMenuAberto = false;
        if (novo & ORBIS_PAD_BUTTON_CROSS) {
            ctMenuAberto = false;
            if (ctMenuSel == 0) ctAbrirForm(-1);
            else if (ctMenuSel == 1) { ctGer = 1; ctGerSel = 0; }
            else if (ctMenuSel == 2) { ctGer = 2; ctGerSel = 0; }
            else if (ctMenuSel == 3) { ctSort = (ctSort + 1) % 4; ctOrdenar(); }
            else if (ctMenuSel == 4) { ctFiltro[0] = 0; ctOrdenar(); }
            else if (ctOrdTotal) { if (ctConfirmar()) ctExcluir(ctOrd[ctSel]); else ctMenuAberto = true; }
        }
        return false;
    }
    if (s & ORBIS_PAD_BUTTON_UP) ctSel = ctOrdTotal ? (ctSel + ctOrdTotal - 1) % ctOrdTotal : 0;
    if (s & ORBIS_PAD_BUTTON_DOWN) ctSel = ctOrdTotal ? (ctSel + 1) % ctOrdTotal : 0;
    if (novo & ORBIS_PAD_BUTTON_CROSS) { if (ctOrdTotal) ctAbrirForm(ctOrd[ctSel]); }
    if (novo & ORBIS_PAD_BUTTON_SQUARE) ctAbrirForm(-1);
    if (novo & ORBIS_PAD_BUTTON_TRIANGLE) { ctMenuAberto = true; ctMenuSel = 0; }
    if (novo & ORBIS_PAD_BUTTON_R2) { ctSort = (ctSort + 1) % 4; ctOrdenar(); }
    if (novo & (ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1)) {
        // Filtro: "todas" -> cada tag do catálogo -> "todas".
        int atual = -1;
        for (int i = 0; i < ctTagTotal; i++) if (!strcmp(ctTags[i], ctFiltro)) atual = i;
        int prox = (novo & ORBIS_PAD_BUTTON_R1) ? atual + 1 : atual - 1;
        if (prox < -1) prox = ctTagTotal - 1;
        if (prox >= ctTagTotal) prox = -1;
        if (prox < 0) ctFiltro[0] = 0; else snprintf(ctFiltro, sizeof(ctFiltro), "%s", ctTags[prox]);
        ctOrdenar(); ctSel = 0;
    }
    if (novo & ORBIS_PAD_BUTTON_CIRCLE) return true;
    return false;
}

static void ctAbrirTela(void) {
    ctCarregar(); ctOrdenar();
    ctVista = CT_VISTA_LISTA; ctGer = 0; ctMenuAberto = false; ctSel = 0;
}
static void agAbrirTela(void) {
    agGarantir();
    agIrParaHoje();
    agFoco = AG_FOCO_CAL; agMenuAberto = false; agListaSel = 0;
}
