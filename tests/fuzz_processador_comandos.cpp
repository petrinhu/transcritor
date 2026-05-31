// ─────────────────────────────────────────────────────────────────────────────
// Fuzz harness — ProcessadorComandos::processar — W4 T03
//
// Alvo: o parser de comandos de voz estruturais. processar() recebe texto do
// MotorWhisper (atacante-controlável via áudio) e:
//   - detecta comandos de AÇÃO ("apagar tudo", "salvar transcrição"...) e emite
//     sinais Qt;
//   - converte seções/listas/pontuação por uma cadeia de QRegularExpression;
//   - mantém ESTADO mutável (m_emLista) entre chamadas.
//
// Modelo de ameaça:
//   - CWE-20  Improper Input Validation — bytes/UTF-8 arbitrários.
//   - CWE-1333 ReDoS — processarSecoes monta "(?:nova seção|seção|título)\s+([\w\s]+)";
//     o grupo "[\w\s]+" sobre texto longo+adverso é o ponto de atenção de
//     backtracking. O harness inclui inputs longos para estressar isso.
//   - Reentrância de estado: alternar entre instância FRESCA e instância
//     PERSISTENTE força transições m_emLista true<->false em ordens arbitrárias.
//   - Sem crash; índices de replace por captura não podem sair de faixa.
//
// SIDE-EFFECTS DOS SINAIS (constraint da tarefa):
//   Os 7 sinais herdados de IProcessadorComandos (comandoLimpar/Copiar/Salvar/
//   pausar/continuar/apagarUltima/ajuda) disparariam ações reais de UI se
//   conectados aos slots da JanelaPrincipal. Aqui NÃO conectamos a nenhum slot
//   real — conectamos a lambdas inócuas (apenas incrementam um contador), o que:
//     (a) confirma que `emit` num sinal herdado de porta QObject não crasha;
//     (b) garante ZERO efeito colateral fora do processo (sem clipboard, sem
//         arquivo, sem FakeInput/D-Bus).
//   Equivale ao "use mocks ou QSKIP real signals" pedido: o mock é o sink local.
//
// Engine: AFL++ (afl-clang-fast++) e libFuzzer (clang++ -fsanitize=fuzzer).
// Requer QCoreApplication vivo (QObject/QRegularExpression).
// ─────────────────────────────────────────────────────────────────────────────

#include <cstdint>
#include <cstddef>
#include <atomic>

#include <QString>
#include <QVector>
#include <QObject>
#include <QCoreApplication>
#include <QTemporaryDir>

#include "middleware/processador_comandos.hpp"

namespace {

// Contador de sinais — sink inócuo. Substitui os slots reais de UI: nenhum
// efeito colateral fora do processo. Atômico relaxed para o otimizador não
// eliminar o incremento (e thread-safe se um dia o driver paralelizar).
std::atomic<unsigned long> g_sinais{0};

bool ensureApp() {
    static bool ok = [] {
        static QTemporaryDir sandbox;
        if (sandbox.isValid()) {
            qputenv("HOME", sandbox.path().toUtf8());
            qputenv("XDG_DATA_HOME", (sandbox.path() + "/data").toUtf8());
            qputenv("XDG_CONFIG_HOME", (sandbox.path() + "/config").toUtf8());
        }
        static int argc = 1;
        static char arg0[] = "fuzz_processador_comandos";
        static char* argv[] = {arg0, nullptr};
        static QCoreApplication app(argc, argv);
        return QCoreApplication::instance() != nullptr;
    }();
    return ok;
}

// Conecta TODOS os 7 sinais da porta a um sink local (mock). Chamado uma vez por
// instância criada. Garante que emitir é exercitado sem efeito colateral real.
void ligarSinaisAoSink(ProcessadorComandos* pc) {
    auto bump = [] { g_sinais.fetch_add(1, std::memory_order_relaxed); };
    QObject::connect(pc, &ProcessadorComandos::comandoLimparSolicitado,  pc, bump);
    QObject::connect(pc, &ProcessadorComandos::comandoCopiarSolicitado,  pc, bump);
    QObject::connect(pc, &ProcessadorComandos::comandoSalvarSolicitado,  pc, bump);
    QObject::connect(pc, &ProcessadorComandos::pausarSolicitado,         pc, bump);
    QObject::connect(pc, &ProcessadorComandos::continuarSolicitado,      pc, bump);
    QObject::connect(pc, &ProcessadorComandos::apagarUltimaSolicitado,   pc, bump);
    QObject::connect(pc, &ProcessadorComandos::ajudaSolicitada,          pc, bump);
}

// Materializa o resultado (força ASan a tocar cada byte). Pega leitura OOB
// latente nos replace()/captured por índice.
void drenarResultado(const QString& s) {
    const QVector<uint> ucs4 = s.toUcs4();
    volatile uint sink = 0;
    for (uint cp : ucs4) sink ^= cp;
    (void)sink;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size) {
    if (!ensureApp()) return 0;

    const QString texto = QString::fromUtf8(
        reinterpret_cast<const char*>(Data), static_cast<int>(Size));

    // (A) Instância PERSISTENTE: m_emLista carrega entre execuções do loop do
    //     fuzzer -> exercita transições de estado em ordem arbitrária ditada pelo
    //     corpus (cobre o bug-clássico de flag de estado preso).
    static ProcessadorComandos persistente;
    static bool ligado = (ligarSinaisAoSink(&persistente), true);
    (void)ligado;
    drenarResultado(persistente.processar(texto));

    // (B) Instância FRESCA: estado inicial limpo (m_emLista=false). Garante que o
    //     mesmo input é testado também sem contaminação de estado anterior.
    {
        ProcessadorComandos fresca;
        ligarSinaisAoSink(&fresca);
        drenarResultado(fresca.processar(texto));
    }

    return 0;
}
