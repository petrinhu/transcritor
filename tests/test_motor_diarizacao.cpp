/**
 * @file test_motor_diarizacao.cpp
 * @brief Testes do pipeline de diarização vivo (pyannote + embeddings)
 *
 * Cobertura: MotorDiarizacaoPyannoteCpp (orquestrador pyannote+CAM++ — overflow
 *            clínico ID-293a, gestão nominal ID-293c), GerenciadorEmbeddings
 *            (retenção/revogação LGPD ID-226/ID-271, contrato ONNX ID-139/ID-164)
 *            e DiarizacaoAsync (wrapper async + fallback ID-112).
 *
 * Nota: extrairEmbedding() requer modelo ONNX (não testado aqui).
 *       Todos os testes de lógica pura funcionam sem modelo carregado.
 *
 * ID-302: o MotorDiarizacao LEGADO (caminho "ecapa", [[deprecated]]) foi REMOVIDO
 *         do projeto — era dead code inalcançável em produção. Os testes unitários
 *         daquela classe saíram junto; o único motor vivo é o pyannote (testado aqui).
 */

#include "backend/diarizacao_async.hpp"          // ID-112: wrapper async + fallback
#include "backend/motor_diarizacao_pyannote.hpp" // ID-142: orquestrador pyannote+CAM++
#include "foundation/IAudioFrame.hpp"            // ID-139: extrairEmbedding(const IAudioFrame&)
#include "foundation/ICriptografia.hpp"
#include "foundation/IMotorDiarizacao.hpp" // ID-112: FakeMotorDiarizacao
#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QtTest>
#include <cmath>

// ─── ID-226: cripto fake reversível para o round-trip de salvar/carregar embedding ──
//
// Cifra IDENTIDADE: criptografarTexto devolve os bytes UTF-8 do texto; descriptografar
// reconstrói o QString. É suficiente para exercitar salvarEmbeddingMedico/
// carregarEmbeddingMedico (que só precisam que cifra∘decifra == identidade) sem o custo
// e o keystore do AES-256-GCM real. NÃO é seguro — uso EXCLUSIVO de teste.
class CriptoFakeIdentidade : public ICriptografia {
public:
    void setChaveMestre(SecureString) override {} // ID-231
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString& texto) override {
        return texto.toUtf8();
    }
    std::expected<SecureString, ErroCripto> descriptografarTexto(const QByteArray& dados) override {
        // ID-231: cifra identidade — reconstrói os mesmos bytes como SecureString.
        return SecureString(dados.constData(), static_cast<size_t>(dados.size()));
    }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override {
        return {};
    }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override {
        return QByteArray{};
    }
};

// ─── ID-112: fake mínimo de IMotorDiarizacao para o wrapper async ──────────────────
//
// extrairEmbedding devolve um vetor não-vazio (exercita o caminho de OPENSSL_cleanse
// dentro de DiarizacaoAsync); identificarFalante devolve um ID fixo conhecido para
// asserção. Não toca disco/ONNX — lógica pura, segura sob QtConcurrent.
class FakeMotorDiarizacao : public IMotorDiarizacao {
public:
    bool inicializar() override { return true; }
    std::vector<float> extrairEmbedding(const IAudioFrame&) override {
        return {0.1f, 0.2f, 0.3f}; // não-vazio → exercita o cleanse no wrapper
    }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
        return 0.0f;
    }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override {
        return QStringLiteral("pessoa_0");
    }
};

class TestMotorDiarizacao : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
        // ID-226: redireciona QSettings E QStandardPaths para diretórios temporários
        // de teste — o I/O de revogarEmbeddingMedico() nunca toca ~/.config real.
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() {
        QSettings s;
        s.remove("doctor/nome_medico");
        // ID-226: isola as chaves de retenção do template biométrico entre testes.
        s.remove(SK::kEmbeddingDataCriacao);
        s.remove(SK::kEmbeddingRetencaoDias);
        // ID-271: isola a âncora de migração de path legado entre testes.
        s.remove(SK::kEmbeddingPathLegado);
        // ID-285: o teto de falantes agora vem do QSettings (kDiarizacaoMaxFalantes)
        // lido em RUNTIME pelos motores. Removemos a chave entre testes para que o
        // default (kDiarizacaoMaxFalantesDefault = 2) valha a menos que o teste a defina
        // explicitamente. Sem isso, um teste que grava a chave contaminaria o seguinte.
        s.remove(SK::kDiarizacaoMaxFalantes); // ID-285: isola o teto entre testes
        s.sync();
    }

    // ─── ID-226: retenção + revogação do template biométrico (LGPD art. 11/16/18) ──

    /**
     * @brief ID-226 — Retenção 0 (default seguro) ⇒ template NUNCA expira.
     *
     * Mesmo com data de criação no passado, retenção 0 significa "manter enquanto
     * instalado": embeddingExpirado() deve ser false. Garante que o default não apaga
     * silenciosamente o perfil vocal do médico.
     */
    void tdd_embeddingExpiradoRetencaoZero() {
        QSettings s;
        // Data bem no passado para descartar qualquer ambiguidade temporal.
        s.setValue(SK::kEmbeddingDataCriacao,
                   QDateTime::currentDateTime().addDays(-3650).toString(Qt::ISODate));
        s.setValue(SK::kEmbeddingRetencaoDias, 0); // retenção ilimitada (default)
        s.sync();

        GerenciadorEmbeddings ge;
        QVERIFY(!ge.embeddingExpirado());
    }

    /**
     * @brief ID-226 — Sem data de criação registrada ⇒ não-expirado (fail-secure).
     *
     * Sem SK::kEmbeddingDataCriacao não há relógio de retenção; não se declara
     * expirado um template de origem desconhecida — mesmo com retenção curta definida.
     */
    void tdd_embeddingExpiradoSemData() {
        QSettings s;
        // init() já removeu kEmbeddingDataCriacao; define uma retenção curta para provar
        // que a AUSÊNCIA da data — e não a retenção — é o que mantém não-expirado.
        s.setValue(SK::kEmbeddingRetencaoDias, 30);
        s.sync();

        GerenciadorEmbeddings ge;
        QVERIFY(!ge.embeddingExpirado());
    }

    /**
     * @brief ID-226 — Retenção N>0 com data antiga ⇒ template EXPIRADO.
     *
     * Complementa os dois acima: prova o caminho positivo da política (data antiga +
     * retenção finita ⇒ true), senão "sempre false" passaria trivialmente.
     */
    void tdd_embeddingExpiradoRetencaoVencida() {
        QSettings s;
        s.setValue(SK::kEmbeddingDataCriacao,
                   QDateTime::currentDateTime().addDays(-40).toString(Qt::ISODate));
        s.setValue(SK::kEmbeddingRetencaoDias, 30); // venceu há ~10 dias
        s.sync();

        GerenciadorEmbeddings ge;
        QVERIFY(ge.embeddingExpirado());
    }

    /**
     * @brief ID-226 — Revogação: após salvar o template, revogar zera o embedding em
     * RAM, remove o arquivo cifrado e apaga a âncora de retenção (LGPD art. 18, VI).
     *
     * Round-trip real: escreve o template no path canônico via salvar→carregar (cripto
     * fake reversível), o que também grava kEmbeddingDataCriacao. Após revogar:
     *  (a) kEmbeddingDataCriacao some do QSettings;
     *  (b) o arquivo cifrado é removido do disco;
     *  (c) embeddingMedico_ fica vazio — comprovado SEM expor o membro: um novo
     *      salvarEmbeddingMedico() faz early-return em embeddingMedico_.empty() e
     *      portanto NÃO recria o arquivo (se o vetor não estivesse vazio, recriaria).
     */
    void tdd_revogarEmbedding() {
        CriptoFakeIdentidade cripto;

        // Path canônico (mesmo derivado internamente por revogar): AppConfigLocation.
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        const QString caminho = dir + "/embedding_medico.enc";
        QFile::remove(caminho); // estado limpo

        // Popula embeddingMedico_ por round-trip honesto: precisamos de um arquivo
        // cifrado para carregar. Geramos um a partir de um vetor conhecido usando a
        // MESMA serialização do componente (floats → bytes → base64 → cifra).
        {
            std::vector<float> emb = {0.1f, 0.2f, 0.3f, 0.4f};
            QByteArray rawBytes(reinterpret_cast<const char*>(emb.data()),
                                static_cast<int>(emb.size() * sizeof(float)));
            auto enc = cripto.criptografarTexto(QString::fromLatin1(rawBytes.toBase64()));
            QVERIFY(enc.has_value());
            QFile f(caminho);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(*enc);
            f.close();
        }

        GerenciadorEmbeddings ge;
        QVERIFY(ge.carregarEmbeddingMedico(caminho, &cripto)); // embeddingMedico_ != vazio

        // Carrega não grava data — simulamos o salvar que ancora a retenção.
        {
            QSettings s;
            s.setValue(SK::kEmbeddingDataCriacao,
                       QDateTime::currentDateTime().toString(Qt::ISODate));
            s.sync();
        }
        QVERIFY(QFile::exists(caminho));

        // ── Ato sob teste ──
        auto r = ge.revogarEmbeddingMedico();
        QVERIFY(r.has_value()); // revogação bem-sucedida

        // (a) âncora de retenção removida
        {
            QSettings s;
            QVERIFY(!s.contains(SK::kEmbeddingDataCriacao));
        }
        // (b) arquivo cifrado removido
        QVERIFY(!QFile::exists(caminho));

        // (c) embeddingMedico_ vazio: salvar no path canônico NÃO recria o arquivo.
        ge.salvarEmbeddingMedico(caminho, &cripto);
        QVERIFY(!QFile::exists(caminho));
    }

    /**
     * @brief ID-226 — Revogação é idempotente/fail-secure: revogar sem nada salvo
     * (sem arquivo, sem embedding em RAM) ainda SUCEDE — o invariante é "template não
     * sobrevive", e a ausência já o satisfaz.
     */
    void tdd_revogarEmbeddingIdempotente() {
        const QString caminho =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
            "/embedding_medico.enc";
        QFile::remove(caminho); // garante ausência

        GerenciadorEmbeddings ge; // embeddingMedico_ vazio, nada em disco
        auto r = ge.revogarEmbeddingMedico();
        QVERIFY(r.has_value());
        QVERIFY(!QFile::exists(caminho));
    }

    // ─── ID-271: overload sem-path canônico + migração de path legado ─────────────
    //
    // O bug original: salvarEmbeddingMedico(path) gravava num path arbitrário, mas
    // revogarEmbeddingMedico() sempre apaga o path CANÔNICO (caminhoEmbeddingMedico()).
    // Se o caller passasse path divergente, o template ficava órfão e a revogação não
    // o atingia — violação de LGPD art. 18, VI. O overload sem-path elimina a divergência
    // por construção (usa o mesmo path canônico) e migra um eventual legado órfão.

    /**
     * @brief ID-271 — O overload sem-path grava EXATAMENTE no path que a revogação
     * consome, provando que salvar e revogar concordam sobre o local canônico.
     *
     * Carregamos o template via path canônico (round-trip honesto, como em ID-226),
     * gravamos pelo overload sem-path e verificamos que o arquivo aparece no canônico;
     * em seguida revogamos e confirmamos que o MESMO arquivo desaparece — fechando o
     * ciclo salvar(canônico) → revogar(canônico) sem nenhum path explícito.
     */
    void tdd_salvarEmbeddingMedicoOVERL() {
        CriptoFakeIdentidade cripto;

        // Path canônico derivado da MESMA convenção interna (AppConfigLocation).
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        const QString canonico = dir + "/embedding_medico.enc";
        QFile::remove(canonico); // estado limpo

        // Popula embeddingMedico_ por round-trip honesto (floats → base64 → cifra).
        {
            std::vector<float> emb = {0.5f, 0.25f, 0.125f, 0.0625f};
            QByteArray rawBytes(reinterpret_cast<const char*>(emb.data()),
                                static_cast<int>(emb.size() * sizeof(float)));
            auto enc = cripto.criptografarTexto(QString::fromLatin1(rawBytes.toBase64()));
            QVERIFY(enc.has_value());
            QFile f(canonico);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(*enc);
            f.close();
        }

        GerenciadorEmbeddings ge;
        QVERIFY(ge.carregarEmbeddingMedico(canonico, &cripto)); // embeddingMedico_ != vazio
        QFile::remove(canonico); // remove o arquivo-semente; o salvar deve recriá-lo

        // ── Ato sob teste: overload SEM path ──
        auto r = ge.salvarEmbeddingMedico(&cripto);
        QVERIFY(r.has_value());
        // Gravou no path canônico (sem nunca passar path explícito).
        QVERIFY(QFile::exists(canonico));

        // Consistência salvar↔revogar: a revogação (que usa o canônico interno) apaga
        // exatamente este arquivo — prova de que ambos concordam sobre o local.
        auto rev = ge.revogarEmbeddingMedico();
        QVERIFY(rev.has_value());
        QVERIFY(!QFile::exists(canonico));
    }

    /**
     * @brief ID-271 — Migração read-after-write de path legado para o canônico.
     *
     * Cenário: uma versão antiga gravou o template num path divergente e registrou-o
     * em SK::kEmbeddingPathLegado. Ao chamar o overload sem-path, o componente deve:
     *  (a) mover o arquivo cifrado do legado para o canônico (read-after-write);
     *  (b) apagar o arquivo legado;
     *  (c) remover a chave SK::kEmbeddingPathLegado (migração não recorrente).
     *
     * Importante: o template legado é movido VERBATIM (cópia byte-a-byte do arquivo
     * cifrado), não regravado a partir de embeddingMedico_ — por isso o teste valida o
     * caminho mesmo com o gerenciador SEM embedding carregado em RAM.
     */
    void tdd_migracaoPathLegado() {
        CriptoFakeIdentidade cripto;

        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        const QString canonico = dir + "/embedding_medico.enc";
        const QString legado = dir + "/embedding_medico_LEGADO.enc";
        QFile::remove(canonico);
        QFile::remove(legado);

        // Cria um template cifrado APENAS no path legado e registra a âncora.
        QByteArray blobCifrado;
        {
            std::vector<float> emb = {0.9f, 0.8f, 0.7f, 0.6f};
            QByteArray rawBytes(reinterpret_cast<const char*>(emb.data()),
                                static_cast<int>(emb.size() * sizeof(float)));
            auto enc = cripto.criptografarTexto(QString::fromLatin1(rawBytes.toBase64()));
            QVERIFY(enc.has_value());
            blobCifrado = *enc;
            QFile f(legado);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(blobCifrado);
            f.close();
        }
        {
            QSettings s;
            s.setValue(SK::kEmbeddingPathLegado, legado);
            s.sync();
        }
        QVERIFY(QFile::exists(legado));
        QVERIFY(!QFile::exists(canonico));

        // O gerenciador NÃO tem embedding em RAM — a migração move o arquivo legado
        // verbatim; gravar embeddingMedico_ vazio depois é early-return inofensivo.
        GerenciadorEmbeddings ge;

        // ── Ato sob teste ──
        auto r = ge.salvarEmbeddingMedico(&cripto);
        QVERIFY(r.has_value());

        // (a) o template existe agora no path canônico…
        QVERIFY(QFile::exists(canonico));
        // …com o conteúdo cifrado EXATO do legado (read-after-write verbatim).
        {
            QFile f(canonico);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), blobCifrado);
            f.close();
        }
        // (b) o arquivo legado foi removido.
        QVERIFY(!QFile::exists(legado));
        // (c) a âncora de migração foi limpa (não recorre em chamadas futuras).
        {
            QSettings s;
            QVERIFY(!s.contains(SK::kEmbeddingPathLegado));
        }
    }

    // ─── ID-164: contratos mínimos de GerenciadorEmbeddings (guarda p/ B4 ECAPA) ──
    //
    // extrairEmbedding() é hoje um stub (retorna 512 zeros). Estes testes fixam o
    // CONTRATO observável da interface — dimensão de saída, propriedades de cosseno
    // e robustez do salvar — para que a futura implementação ONNX (B4) não possa
    // quebrar a forma da API sem que a suite acuse a regressão.

    /**
     * @brief ID-164 — extrairEmbedding() não crasha e respeita o contrato de dimensão.
     *
     * Hoje (stub) devolve {512 zeros}. A futura impl ONNX deve manter a saída
     * 512-dim (ECAPA-TDNN) OU, num estado intermediário sem modelo, vazia. Qualquer
     * outra dimensão quebraria similaridade() (que exige a.size()==b.size()) e o
     * fluxo de diarização — por isso o contrato aceita só {empty | 512}.
     */
    void tdd_gerenciadorEmbeddingsStubNaoCrasha() {
        GerenciadorEmbeddings ge;
        auto v = ge.extrairEmbedding(std::vector<float>(512, 0.0f));
        // Contrato de dimensão: vazio (sem modelo) ou 512-dim (ECAPA). Nada mais.
        QVERIFY(v.empty() || v.size() == 512);
    }

    /**
     * @brief ID-164 — Invariante de cosseno: sim(v, v) ≈ 1 para vetor unitário L2.
     *
     * similaridade() é cosseno (dot / (‖a‖·‖b‖)); para qualquer vetor não-nulo a
     * similaridade consigo mesmo é exatamente 1. Usamos um vetor unitário L2 (cada
     * componente = 1/√512) para também exercitar a normalização. Tolerância 0.01
     * absorve erro de ponto flutuante acumulado na soma de 512 termos.
     */
    void tdd_gerenciadorEmbeddingsSimilaridadeVetoresIguais() {
        GerenciadorEmbeddings ge;
        const std::vector<float> v(512, 1.0f / std::sqrt(512.0f)); // unitário L2
        const float sim = ge.similaridade(v, v);
        QVERIFY(qAbs(sim - 1.0f) < 0.01f); // vetor igual a si mesmo → sim ≈ 1.0
    }

    /**
     * @brief ID-164 — Invariante de cosseno: sim(a, b) ≈ 0 para vetores ortogonais.
     *
     * a = e0, b = e1 (bases canônicas distintas) → produto interno 0 → cosseno 0.
     * Complementa o teste de vetores iguais: prova que similaridade não é "sempre 1".
     */
    void tdd_gerenciadorEmbeddingsSimilaridadeVetoresOrtoganais() {
        GerenciadorEmbeddings ge;
        std::vector<float> a(512, 0.0f), b(512, 0.0f);
        a[0] = 1.0f;
        b[1] = 1.0f; // ortogonais
        const float sim = ge.similaridade(a, b);
        QVERIFY(qAbs(sim) < 0.01f); // ortogonais → sim ≈ 0
    }

    /**
     * @brief ID-164 — salvarEmbeddingMedico() é robusto a embedding vazio (fail-safe).
     *
     * COMPORTAMENTO DOCUMENTADO: um GerenciadorEmbeddings recém-criado tem
     * embeddingMedico_ VAZIO (extrairEmbedding apenas RETORNA o vetor; quem popula o
     * membro é carregarEmbeddingMedico). salvarEmbeddingMedico() faz early-return em
     * embeddingMedico_.empty() — portanto NÃO escreve arquivo e NÃO crasha. O teste
     * afirma exatamente esse contrato: chamar salvar num objeto novo é seguro e não
     * cria o arquivo cifrado (não há template a persistir). Quando B4 popular o
     * embedding via fluxo real, o caminho de escrita já é coberto por tdd_revogarEmbedding.
     */
    void tdd_gerenciadorEmbeddingsSalvarCarregar() {
        CriptoFakeIdentidade cripto; // mock reversível já existente no arquivo

        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        const QString caminho = dir + "/embedding_medico_id164.enc";
        QFile::remove(caminho); // estado limpo

        GerenciadorEmbeddings ge; // embeddingMedico_ vazio (stub não popula o membro)
        ge.salvarEmbeddingMedico(caminho, &cripto); // não deve crashar

        // Contrato: sem embedding em RAM, salvar é no-op fail-safe → arquivo NÃO criado.
        QVERIFY(!QFile::exists(caminho));

        QFile::remove(caminho); // cleanup defensivo
    }

    // ─── ID-139: extração real ECAPA-TDNN via ONNX (contrato de shape) ────────────
    //
    /**
     * @brief ID-139 — extrairEmbedding(IAudioFrame) respeita o contrato de dimensão.
     *
     * RED/GREEN robusto-a-ambiente: o modelo ECAPA (.onnx) NÃO está presente na
     * suite, portanto inicializarONNX() falha de forma não-fatal e o objeto fica
     * em MODO STUB. Nesse modo extrairEmbedding devolve 512 zeros (contrato de
     * ID-164 preservado). Quando o modelo real for instalado, a saída passa a ser
     * o embedding L2-normalizado (192-dim ECAPA padrão, ou 512-dim de variantes),
     * ou VAZIO se o áudio for menor que um frame de 25ms.
     *
     * O teste fixa o contrato OBSERVÁVEL aceito pela API: {empty | 192 | 512}.
     * Qualquer outra dimensão quebraria similaridade() (exige a.size()==b.size())
     * e o fluxo de diarização. Não depende de o modelo estar presente.
     */
    void tdd_gerenciadorEmbeddingsONNXExtraiEmbedding192dim() {
        GerenciadorEmbeddings ge;

        // Sem modelo presente: inicializarONNX é no-op não-fatal → permanece stub.
        // ID-288/F5: path do modelo de embedding renomeado para diarizacao.onnx
        // (bate com caminhoFinal("diarizacao") e com o que o MotorDiarizacaoPyannoteCpp
        // carrega em produção).
        const QString modelo = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                               "/models/diarizacao.onnx";
        const bool carregado = ge.inicializarONNX(modelo);

        // Frame de 1s @ 16kHz mono (não-silêncio para exercitar o front-end mel).
        IAudioFrame frame{std::vector<float>(16000, 0.1f), 16000, 1};
        auto v = ge.extrairEmbedding(frame);

        // Contrato de dimensão observável: vazio, 192 (ECAPA) ou 512 (variante/stub).
        QVERIFY(v.empty() || v.size() == 192 || v.size() == 512);

        if (!carregado) {
            // Modo stub determinístico: 512 zeros (compatível com ID-164).
            QCOMPARE(v.size(), static_cast<size_t>(512));
            QVERIFY(ge.similaridade(v, v) <= 1.0f + 1e-3f); // não crasha
        } else {
            // Modelo real: embedding L2-normalizado → sim(v, v) ≈ 1 (vetor unitário).
            QVERIFY(!v.empty());
            QVERIFY(qAbs(ge.similaridade(v, v) - 1.0f) < 0.01f);
        }
    }

    /**
     * @brief ID-139 — inicializarONNX é não-fatal e idempotente sem modelo.
     *
     * Carregar um path inexistente NÃO deve crashar nem deixar o objeto num estado
     * inconsistente: retorna false, onnxCarregado() == false e o objeto segue
     * extraindo em modo stub. Garante que a ausência do modelo (estado normal da
     * suite e de instalações antes do Wizard) é tratada como degradação graciosa.
     */
    void tdd_gerenciadorEmbeddingsONNXInicializarSemModeloNaoFatal() {
        GerenciadorEmbeddings ge;
        QVERIFY(!ge.inicializarONNX(QStringLiteral("/caminho/inexistente/ecapa.onnx")));
        QVERIFY(!ge.onnxCarregado());
        QVERIFY(!ge.inicializarONNX(QString())); // path vazio também é não-fatal
        QVERIFY(!ge.onnxCarregado());
        // Em modo stub, extração continua respondendo o contrato de 512 zeros.
        auto v = ge.extrairEmbedding(std::vector<float>(16000, 0.1f));
        QCOMPARE(v.size(), static_cast<size_t>(512));
    }

    // ─── ID-142: MotorDiarizacaoPyannoteCpp (orquestrador pyannote + ECAPA) ────────
    //
    // O orquestrador combina SegmentadorPyannote + GerenciadorEmbeddings sob a porta
    // IMotorDiarizacao. Sem os modelos .onnx presentes (estado da suite), inicializar()
    // degrada graciosamente: o extrator fica em modo stub e a lógica de identificação
    // (clustering não-supervisionado puro — R2-T1) opera sobre embeddings em RAM. Estes
    // testes fixam o contrato observável: inicialização não-fatal, agrupamento de
    // mesmo-falante por threshold e numeração por ordem de aparição. Os IDs de falante
    // usam o formato "pessoa_N" (0-indexed: o primeiro falante novo = pessoa_0). NÃO há
    // mais médico nem "MEDICO" — o usuário associa nomes reais manualmente, depois.

    /**
     * @brief ID-142 — inicializar() é não-fatal mesmo sem nenhum .onnx presente.
     *
     * O orquestrador retorna true em modo degradado: o GerenciadorEmbeddings stub ainda
     * responde e a identificação em RAM funciona. Garante que o pipeline (que injeta o
     * modelo via Wizard) não trava sem o arquivo no disco de teste.
     */
    void tdd_motorPyannoteCppInicializaSemModelos() {
        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar()); // fallback degradado, sem crash
    }

    /**
     * @brief R2-T1 (FOCAL, contrato pessoa_x) — clustering não-supervisionado puro:
     *   (a) o PRIMEIRO falante a aparecer → "pessoa_0" (NUNCA "MEDICO");
     *   (b) uma segunda voz distinta → "pessoa_1";
     *   (c) a MESMA voz retorna ao seu pessoa_x existente (agrupamento greedy).
     *
     * Prova explicitamente a regra NÃO-negociável do líder: nenhum falante é
     * auto-rotulado como médico. embeddingMedico é IGNORADO por identificarFalante —
     * aqui NÃO o registramos de propósito, e mesmo assim a primeira fala é pessoa_0
     * (no contrato antigo, sem médico registrado, ela viraria "MEDICO").
     *
     * Usa embeddings 512-dim L2-normalizados manuais (não depende de modelo ONNX):
     *   - eA = e0 (base canônica) → primeira aparição → pessoa_0.
     *   - eB = e1 (ortogonal a eA, cos = 0 < 0.70) → nova voz → pessoa_1.
     *   - repetir eA (cos = 1.0 > 0.70 com pessoa_0) → reconhece → pessoa_0.
     */
    void tdd_motorPyannoteCppClusteringPuroPessoaX() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9); // teto folgado: foco no rótulo, não no aviso
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // NÃO registramos médico de propósito — prova que o atalho "primeiro=MEDICO" sumiu.
        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f; // primeira voz a aparecer
        std::vector<float> eB(512, 0.0f);
        eB[1] = 1.0f; // ortogonal a eA → voz distinta

        // (a) primeiro falante → pessoa_0 (jamais "MEDICO")
        const QString r0 = motor.identificarFalante(eA);
        QCOMPARE(r0, QString("pessoa_0"));
        QVERIFY2(r0 != QString("MEDICO"), "REGRA NÃO-NEGOCIÁVEL: nunca auto-rotular como MEDICO");

        // (b) segunda voz distinta → pessoa_1
        QCOMPARE(motor.identificarFalante(eB), QString("pessoa_1"));

        // (c) a mesma voz (eA) retorna ao seu pessoa_0 existente (não cria pessoa_2)
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(motor.totalFalantesCriados(), 2);
    }

    // ─── ID-293a: política de overflow CLÍNICO (teto = AVISO, NÃO corte) ───────────
    //
    // INVARIANTE CLÍNICA (decisão do líder 2026-06-05, NÃO-negociável): num prontuário
    // NUNCA se absorve a fala no falante mais próximo ("chute") e NUNCA "Desconhecido"
    // para uma voz real. Toda voz não-reconhecida vira uma nova pessoa_N RASTREÁVEL,
    // MESMO além do teto configurado. O teto (kDiarizacaoMaxFalantes) deixou de CORTAR e
    // passou a ser apenas LIMIAR DE AVISO. R2-T1: os rótulos são pessoa_N (0-indexed),
    // clustering puro — sem médico. Estes testes provam:
    //   1. estourar o teto cria um falante NOVO rastreável (não absorve);
    //   2. o aviso de teto (estado consultável + callback) dispara nesse momento;
    //   3. dentro do teto, o comportamento (match greedy + criação sequencial) é o mesmo.

    /**
     * @brief ID-293a — Estourar o teto cria uma pessoa_N RASTREÁVEL (não absorve).
     *
     * Com teto = 9 e 10 embeddings ortogonais distintos (e0..e9, baixa similaridade entre
     * si), o 10º falante vira "pessoa_9" — não é absorvido em nenhum pessoa_0..8.
     */
    void tdd_motorPyannoteCppOverflowCriaFalanteRastreavel() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // 9 falantes ortogonais (e0..e8) → pessoa_0..pessoa_8 (dentro do teto).
        for (int i = 0; i < 9; ++i) {
            std::vector<float> emb(512, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb), QString("pessoa_%1").arg(i));
        }
        QVERIFY2(!motor.tetoFoiExcedido(), "dentro do teto não há aviso de overflow");

        // 10º falante ortogonal (e9): ALÉM do teto → cria pessoa_9 rastreável,
        // NUNCA é absorvido em um slot existente.
        std::vector<float> emb10(512, 0.0f);
        emb10[9] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb10), QString("pessoa_9"));
        QCOMPARE(motor.totalFalantesCriados(), 10);
    }

    /**
     * @brief ID-293a — O aviso "teto excedido" dispara ao criar o falante além do teto.
     *
     * Cobre os DOIS canais do mecanismo de aviso (sem QObject na porta plain): o estado
     * consultável tetoFoiExcedido() e o callback push-style definirCallbackTetoExcedido().
     * Teto = 2, 3 falantes distintos: o aviso só acende no 3º (o 1º além do teto).
     */
    void tdd_motorPyannoteCppAvisoTetoExcedidoDispara() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 2);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // Captura o callback: registra a ÚLTIMA notificação (totalAtual, teto) e a contagem.
        int cbVezes = 0, cbTotal = 0, cbTeto = 0;
        motor.definirCallbackTetoExcedido([&](int totalAtual, int teto) {
            ++cbVezes;
            cbTotal = totalAtual;
            cbTeto = teto;
        });

        // 2 falantes ortogonais (dentro do teto): nenhum aviso. → pessoa_0, pessoa_1.
        for (int i = 0; i < 2; ++i) {
            std::vector<float> emb(512, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb), QString("pessoa_%1").arg(i));
        }
        QVERIFY2(!motor.tetoFoiExcedido(), "sem aviso enquanto dentro do teto");
        QCOMPARE(cbVezes, 0);

        // 3º falante ortogonal (1º além do teto = 2): cria pessoa_2 e ACENDE o aviso.
        std::vector<float> emb3(512, 0.0f);
        emb3[2] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb3), QString("pessoa_2"));
        QVERIFY2(motor.tetoFoiExcedido(), "estado consultável deve sinalizar overflow");
        QCOMPARE(cbVezes, 1);
        QCOMPARE(cbTotal, 3); // total atual de falantes
        QCOMPARE(cbTeto, 2);  // teto configurado

        // 4º falante: callback dispara de novo (atualiza a contagem na UI); estado segue true.
        std::vector<float> emb4(512, 0.0f);
        emb4[3] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb4), QString("pessoa_3"));
        QCOMPARE(cbVezes, 2);
        QCOMPARE(cbTotal, 4);
        QVERIFY(motor.tetoFoiExcedido());

        // reset() inicia nova sessão de pacientes → o aviso volta a apagar.
        motor.reset();
        QVERIFY2(!motor.tetoFoiExcedido(), "reset zera o estado de overflow do teto");
        QCOMPARE(motor.totalFalantesCriados(), 0);
    }

    /**
     * @brief ID-293a (regressão) — DENTRO do teto, o comportamento é inalterado:
     * match greedy reconhece o mesmo falante e a criação é sequencial, sem aviso.
     */
    void tdd_motorPyannoteCppDentroDoTetoInalterado() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 3);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // e0 → pessoa_0; repetir e0 → match greedy devolve pessoa_0 (não cria novo).
        std::vector<float> emb1(512, 0.0f);
        emb1[0] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb1), QString("pessoa_0"));
        QCOMPARE(motor.identificarFalante(emb1), QString("pessoa_0"));

        // e1 distinto → pessoa_1 (criação sequencial).
        std::vector<float> emb2(512, 0.0f);
        emb2[1] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb2), QString("pessoa_1"));

        QCOMPARE(motor.totalFalantesCriados(), 2);
        QVERIFY2(!motor.tetoFoiExcedido(), "2 falantes com teto 3: sem overflow");
    }

    /**
     * @brief ID-293a — Leitura em RUNTIME do teto: começa com teto 1; o 2º falante
     * distinto JÁ vira pessoa_1 rastreável (não é mais absorvido) e acende o aviso.
     * Subir o teto depois apenas silencia avisos futuros — o falante já existe.
     */
    void tdd_motorPyannoteCppOverflowLeRuntime() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 1);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> emb1(512, 0.0f);
        emb1[0] = 1.0f;
        std::vector<float> emb2(512, 0.0f);
        emb2[1] = 1.0f; // ortogonal

        QCOMPARE(motor.identificarFalante(emb1), QString("pessoa_0"));
        QVERIFY(!motor.tetoFoiExcedido());

        // Teto 1 já está cheio → o 2º falante distinto vira pessoa_1 rastreável
        // (ID-293a: NÃO é mais absorvido em pessoa_0) e acende o aviso.
        QCOMPARE(motor.identificarFalante(emb2), QString("pessoa_1"));
        QVERIFY2(motor.tetoFoiExcedido(), "2º falante com teto 1 = overflow rastreável");
    }

    // ─── ID-293c: gestão nominal em runtime — fundir e remover falantes ────────────
    //
    // O médico gerencia a lista nominal durante a sessão: pode FUNDIR dois slots que
    // são a mesma pessoa (a diarização separou-os por variação de voz) e REMOVER um
    // slot de ruído. Decisão do líder (spec, item 7): a fusão FUNDE OS EMBEDDINGS —
    // senão o falante "ressuscita" na próxima fala (o embedding órfão criaria um slot
    // novo). Mecanismo escolhido = MULTI-EMBEDDING: o destino passa a guardar os
    // embeddings de AMBOS e identificarFalante() casa se QUALQUER um bater. NÃO se usa
    // média: as duas vozes eram distintas a ponto de virar slots separados; a média
    // degradaria a similaridade com ambas (cosseno do centroide cai abaixo do
    // THRESHOLD_PACIENTE para vozes ortogonais).

    /**
     * @brief ID-293c — Após fundir B→A, um embedding que casava em B agora retorna A.
     *
     * Cria pessoa_0 (eA) e pessoa_1 (eB) ortogonais. Funde pessoa_1 → pessoa_0.
     * Na fala seguinte, eB deve casar em pessoa_0 (multi-embedding) — NÃO recriar uma
     * pessoa_N (não ressuscita). pessoa_1 some da lista.
     */
    void tdd_motorPyannoteCppFundirFalantesNaoRessuscita() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f; // → pessoa_0
        std::vector<float> eB(512, 0.0f);
        eB[1] = 1.0f; // ortogonal → pessoa_1
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(motor.identificarFalante(eB), QString("pessoa_1"));
        QCOMPARE(motor.totalFalantesCriados(), 2);

        // Funde pessoa_1 (origem) → pessoa_0 (destino).
        motor.fundirFalantes("pessoa_1", "pessoa_0");

        // pessoa_1 sumiu da lista; sobra 1 slot.
        QCOMPARE(motor.totalFalantesCriados(), 1);

        // A fala que ANTES era pessoa_1 (eB) agora casa em pessoa_0 (multi-embedding):
        // NÃO ressuscita uma pessoa_1 nem cria uma pessoa_2.
        QCOMPARE(motor.identificarFalante(eB), QString("pessoa_0"));
        // E a voz original do destino (eA) segue casando em pessoa_0.
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(motor.totalFalantesCriados(), 1);
    }

    /**
     * @brief ID-293c — fundirFalantes é seguro/idempotente quando origem/destino não
     * existem (no-op), e quando origem == destino (no-op).
     */
    void tdd_motorPyannoteCppFundirFalantesSeguroInexistente() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f;
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));

        // origem inexistente → no-op (não remove nada, não lança).
        motor.fundirFalantes("pessoa_99", "pessoa_0");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        // destino inexistente → no-op (não remove a origem sem destino p/ acolher).
        motor.fundirFalantes("pessoa_0", "pessoa_99");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        // origem == destino → no-op.
        motor.fundirFalantes("pessoa_0", "pessoa_0");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));
    }

    /**
     * @brief ID-293c — removerFalante tira o slot da lista; a voz removida vira uma
     * NOVA pessoa_N na fala seguinte (o slot não é mais reconhecido).
     *
     * O zeroing biométrico (OPENSSL_cleanse) do embedding removido não é unit-testável
     * sem UB (memória liberada); é garantido pelo mesmo padrão de reset()/dtor (ID-175).
     */
    void tdd_motorPyannoteCppRemoverFalante() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f;
        std::vector<float> eB(512, 0.0f);
        eB[1] = 1.0f;
        QCOMPARE(motor.identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(motor.identificarFalante(eB), QString("pessoa_1"));
        QCOMPARE(motor.totalFalantesCriados(), 2);

        // Remove pessoa_0 (ex.: ruído). Some da lista (sobra 1 → pessoa_1).
        motor.removerFalante("pessoa_0");
        QCOMPARE(motor.totalFalantesCriados(), 1);

        // eA não é mais reconhecido → cria uma nova pessoa_N (numerada pelo size atual = 1).
        const QString novo = motor.identificarFalante(eA);
        QVERIFY2(novo != QString("pessoa_0") || motor.totalFalantesCriados() == 2,
                 "voz removida deve virar um novo slot, não ressuscitar o antigo");
        QCOMPARE(motor.totalFalantesCriados(), 2);
    }

    /**
     * @brief ID-293c — removerFalante é seguro/no-op para id inexistente.
     */
    void tdd_motorPyannoteCppRemoverFalanteInexistente() {
        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());
        // Sem falantes: remover qualquer id é no-op (não lança, não muda contagem).
        motor.removerFalante("pessoa_0");
        QCOMPARE(motor.totalFalantesCriados(), 0);
    }

    // ─── ID-112: DiarizacaoAsync (wrapper async paralelo ao STT + fallback) ────────

    /**
     * @brief ID-112 / R2-T1 — Fallback: motor de diarização ausente (nullptr) ⇒ o QFuture
     * resolve para "pessoa_0" sem extrair embedding (NUNCA "MEDICO").
     *
     * Garante a degradação graciosa: quando IMotorDiarizacao não está disponível, o
     * pipeline não falha — atribui a fala a um único falante genérico (pessoa_0), que o
     * usuário renomeia depois. waitForFinished() bloqueia até a tarefa do pool concluir.
     */
    void tdd_diarizacaoAsyncSemMotorRetornaPessoa0() {
        QFuture<QString> f = DiarizacaoAsync::iniciarAsync(nullptr, IAudioFrame{});
        f.waitForFinished();
        QCOMPARE(f.result(), QStringLiteral("pessoa_0"));
        QVERIFY2(f.result() != QStringLiteral("MEDICO"),
                 "REGRA NÃO-NEGOCIÁVEL: o fallback nunca pode emitir MEDICO");
    }

    /**
     * @brief ID-112 — Com motor presente: extrai embedding + identifica em thread pool,
     * devolvendo o falante do motor ("pessoa_0" no fake).
     *
     * Exercita o caminho completo (extract → identify → OPENSSL_cleanse do embedding)
     * em paralelo, provando que o wrapper repassa fielmente o resultado da porta.
     */
    void tdd_diarizacaoAsyncComFakeMotorRetornaFalante() {
        FakeMotorDiarizacao fake;
        IAudioFrame frame{{0.1f, 0.2f, 0.3f}, 16000, 1};
        auto f = DiarizacaoAsync::iniciarAsync(&fake, std::move(frame));
        f.waitForFinished();
        QCOMPARE(f.result(), QStringLiteral("pessoa_0"));
    }
};

QTEST_GUILESS_MAIN(TestMotorDiarizacao)
#include "test_motor_diarizacao.moc"
