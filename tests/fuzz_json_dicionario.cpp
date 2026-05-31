// ─────────────────────────────────────────────────────────────────────────────
// Fuzz harness — GerenciadorDicionario (parser JSON) — W4 T03
//
// Alvo: o caminho de parsing JSON do dicionário médico (siglas.json /
// medicamentos.json). O conteúdo é texto livre digitado pelo usuário e o arquivo
// em disco pode ser corrompido/adulterado — portanto o parser DEVE ser robusto a
// bytes arbitrários sem crashar (CWE-20 Improper Input Validation; CWE-502
// Deserialization of Untrusted Data; OWASP A08:2021).
//
// Modelo de ameaça: atacante local OU sync de nuvem corrompido ("~/IDrive")
// entrega um JSON malformado. O carregamento NUNCA deve produzir crash, OOB,
// integer-overflow ou UAF. JSON malformado deve degradar para documento vazio.
//
// Engine: compatível com AFL++ (afl-clang-fast++ + persistent loop) E libFuzzer
// (clang++ -fsanitize=fuzzer). Entry point único: LLVMFuzzerTestOneInput.
//
// Cobertura:
//   1. QJsonDocument::fromJson(bytes)            — parser cru (o coração do alvo)
//   2. extração no formato siglas (array de objetos {chave,significado})
//   3. extração no formato medicamentos (objeto raiz)
//   4. GerenciadorDicionario::adicionarSigla / adicionarMedicamento com string
//      derivada dos bytes (exercita o guarda anti-PII por regex — CWE-1333 ReDoS).
//
// Notas de segurança do harness:
//   - NÃO toca em arquivos reais do usuário: força AppDataLocation para um diretório
//     temporário isolado (TMPDIR/HOME override antes do QCoreApplication).
//   - Sem rede, sem áudio, sem D-Bus.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstdint>
#include <cstddef>
#include <cstdlib>

#include <QByteArray>
#include <QString>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QTemporaryDir>
#include <QStandardPaths>

#include "middleware/gerenciador_dicionario.hpp"

namespace {

// QCoreApplication precisa existir antes de qualquer QString/QStandardPaths.
// Inicializado uma única vez no primeiro input (persistente entre execuções do
// loop do fuzzer). Isola o AppDataLocation num diretório temporário para que
// adicionarSigla/adicionarMedicamento NUNCA escrevam nos dados reais do usuário.
QCoreApplication* ensureApp() {
    static QCoreApplication* app = [] {
        // Redireciona o local de escrita de configs/dados ANTES de instanciar o
        // QCoreApplication, garantindo sandbox de filesystem para o teste.
        static QTemporaryDir sandbox;
        if (sandbox.isValid()) {
            qputenv("HOME", sandbox.path().toUtf8());
            qputenv("XDG_DATA_HOME", (sandbox.path() + "/data").toUtf8());
            qputenv("XDG_CONFIG_HOME", (sandbox.path() + "/config").toUtf8());
            qputenv("XDG_CACHE_HOME", (sandbox.path() + "/cache").toUtf8());
        }
        static int argc = 1;
        static char arg0[] = "fuzz_json_dicionario";
        static char* argv[] = {arg0, nullptr};
        return new QCoreApplication(argc, argv);
    }();
    return app;
}

// Exercita os dois formatos esperados pelo dicionário, sem assumir validade.
void exercitarExtracao(const QByteArray& bruto) {
    QJsonParseError erro{};
    const QJsonDocument doc = QJsonDocument::fromJson(bruto, &erro);

    // Caminho "siglas": array de objetos {chave, significado}.
    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        for (const QJsonValue v : arr) {
            const QJsonObject o = v.toObject();
            // Mesmas chaves lidas em SanitizadorMedico::carregarSiglasJson e em
            // GerenciadorDicionario::adicionarSigla (dedup por "chave").
            const QString chave = o.value(QStringLiteral("chave")).toString();
            const QString sig   = o.value(QStringLiteral("significado")).toString();
            (void)chave.toLower();
            (void)sig.trimmed();
        }
    }

    // Caminho "medicamentos": objeto raiz nome->detalhes.
    if (doc.isObject()) {
        const QJsonObject root = doc.object();
        for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
            const QJsonObject det = it.value().toObject();
            (void)det.value(QStringLiteral("var_fonetica")).toArray();
            (void)det.value(QStringLiteral("marcas")).toArray();
        }
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* Data, size_t Size) {
    ensureApp();

    // 1) Parser cru — o alvo central. JSON malformado NÃO pode crashar.
    const QByteArray bruto(reinterpret_cast<const char*>(Data),
                           static_cast<int>(Size));
    exercitarExtracao(bruto);

    // 2) Caminho de inserção: deriva uma string do input e empurra pelos guardas
    //    anti-PII (regex CPF/CNS/email/RG) + dedup + reescrita JSON do arquivo.
    //    Usa o sandbox de filesystem montado em ensureApp(). Mantém o input
    //    limitado para evitar que o teste vire benchmark de I/O em vez de fuzzing
    //    do parser/regex.
    if (Size > 0) {
        const int corte = static_cast<int>(Size > 512 ? 512 : Size);
        const QString termo = QString::fromUtf8(
            reinterpret_cast<const char*>(Data), corte);

        GerenciadorDicionario dict;
        // adicionarMedicamento: regex anti-PII + dedup + roundtrip JSON objeto.
        (void)dict.adicionarMedicamento(termo);
        // adicionarSigla: usa metade como sigla e metade como significado para
        // exercitar os dois ramos do guarda pareceIdentificadorPessoal().
        const int meio = termo.size() / 2;
        (void)dict.adicionarSigla(termo.left(meio), termo.mid(meio));
    }

    return 0;
}
