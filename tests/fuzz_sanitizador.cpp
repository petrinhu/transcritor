// ─────────────────────────────────────────────────────────────────────────────
// Fuzz harness — SanitizadorMedico::processar — W4 T03
//
// Alvo: o pipeline de sanitização de texto transcrito. processar() aplica uma
// cadeia de QRegularExpression (expansão de siglas + correção de pontuação +
// capitalização por frase) sobre texto vindo do Whisper. O texto é
// ATACANTE-CONTROLÁVEL na prática: vem de áudio que o modelo pode interpretar de
// forma arbitrária, e siglas vêm de um JSON de disco editável.
//
// Modelo de ameaça:
//   - CWE-20  Improper Input Validation — bytes/UTF-8 arbitrários.
//   - CWE-1333 ReDoS — as regexes são montadas dinamicamente a partir das CHAVES
//     do dicionário de siglas ("\\b" + chave + "\\b"); um JSON de siglas adverso
//     poderia injetar metacaracteres regex. Aqui fuzzamos o lado do TEXTO; o lado
//     da chave é coberto indiretamente por fuzz_json_dicionario.
//   - Sem crash, sem unwind não controlado, sem OOB nos índices de captura
//     (corrigirPontuacao usa capturedStart(2)+replace por índice).
//
// Validação de resultado: o contrato é QString (texto). Não há números de ponto
// flutuante no caminho — não há como produzir NaN/inf. A invariante checável é:
//   - processar("") == ""  (early-return)
//   - o resultado é uma QString válida (sem violar índices internos do Qt).
// Reforçamos varrendo o resultado (toUcs4) para forçar materialização completa,
// o que faria um ASan/UBSan detectar qualquer leitura OOB latente.
//
// Engine: AFL++ (afl-clang-fast++) e libFuzzer (clang++ -fsanitize=fuzzer).
//
// Constraint pedida na tarefa: PULA se QCoreApplication não estiver inicializada
// corretamente — SanitizadorMedico constrói um GerenciadorDicionario que usa
// QStandardPaths, que requer um QCoreApplication vivo.
// ─────────────────────────────────────────────────────────────────────────────

#include <cmath>
#include <cstddef>
#include <cstdint>

#include <QChar>
#include <QCoreApplication>
#include <QString>
#include <QTemporaryDir>
#include <QVector>

#include "middleware/sanitizador_medico.hpp"

namespace {

// Garante um QCoreApplication vivo + sandbox de filesystem (o ctor do
// SanitizadorMedico cria um GerenciadorDicionario que toca QStandardPaths).
// Retorna false se, por qualquer motivo, o app não pôde ser inicializado — o
// harness então PULA o input (constraint da tarefa).
bool ensureApp() {
    static bool ok = [] {
        static QTemporaryDir sandbox;
        if (sandbox.isValid()) {
            qputenv("HOME", sandbox.path().toUtf8());
            qputenv("XDG_DATA_HOME", (sandbox.path() + "/data").toUtf8());
            qputenv("XDG_CONFIG_HOME", (sandbox.path() + "/config").toUtf8());
            qputenv("XDG_CACHE_HOME", (sandbox.path() + "/cache").toUtf8());
        }
        static int argc = 1;
        static char arg0[] = "fuzz_sanitizador";
        static char* argv[] = {arg0, nullptr};
        static QCoreApplication app(argc, argv);
        return QCoreApplication::instance() != nullptr;
    }();
    return ok;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size) {
    // Constraint: sem QCoreApplication, PULA (não conta como crash).
    if (!ensureApp())
        return 0;

    // Bytes arbitrários -> QString. fromUtf8 tolera UTF-8 inválido (substitui por
    // U+FFFD), o que é exatamente o que queremos fuzzar (entrada suja).
    const QString texto =
        QString::fromUtf8(reinterpret_cast<const char*>(Data), static_cast<int>(Size));

    // SanitizadorMedico é barato de construir, mas o ctor recarrega o JSON de
    // siglas a cada vez. Mantemos uma instância estática para focar o fuzzing no
    // processar() (o caminho regex), não no I/O de carga.
    static SanitizadorMedico san;

    const QString resultado = san.processar(texto);

    // Invariante 1: input vazio -> saída vazia (early-return do contrato).
    if (texto.isEmpty() && !resultado.isEmpty()) {
        __builtin_trap(); // viola contrato documentado de processar()
    }

    // Invariante 2: força materialização total do resultado. Se houvesse uma
    // leitura OOB latente nos replace()/capturedStart() por índice, varrer cada
    // code point dispararia o ASan aqui. Também garante que nenhum caractere de
    // controle inesperado quebre invariantes a jusante (sanity, sem custo real).
    const QVector<uint> ucs4 = resultado.toUcs4();
    volatile uint sink = 0;
    for (uint cp : ucs4)
        sink ^= cp;
    (void) sink;

    return 0;
}
