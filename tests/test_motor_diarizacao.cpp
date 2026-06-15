/**
 * @file test_motor_diarizacao.cpp
 * @brief Testes unitários do MotorDiarizacao
 *
 * Cobertura: compararEmbeddings (pura matemática), identificarFalante,
 *            registrarMedico, reset, inicialização sem modelo,
 *            nome do médico configurável via QSettings (ID 17).
 *
 * Nota: extrairEmbedding() requer modelo ONNX (não testado aqui).
 *       Todos os testes de lógica pura funcionam sem modelo carregado.
 */

// ID-288/F5: este arquivo testa, entre outros, o MotorDiarizacao LEGADO (caminho
// "ecapa"), agora marcado [[deprecated]] (vide motor_diarizacao.hpp). É o teste
// unitário da própria classe legada — manter a cobertura é legítimo. Suprimimos o
// aviso de deprecated em todo o arquivo (uso intencional, não código de produção).
#if defined(__clang__)
#  pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

#include <QtTest>
#include <QSettings>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include "backend/motor_diarizacao.hpp"
#include "backend/motor_diarizacao_pyannote.hpp"  // ID-142: orquestrador pyannote+ECAPA
#include "backend/diarizacao_async.hpp"           // ID-112: wrapper async + fallback
#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/IMotorDiarizacao.hpp"  // ID-112: FakeMotorDiarizacao
#include "foundation/IAudioFrame.hpp"  // ID-139: extrairEmbedding(const IAudioFrame&)
#include <cmath>
#include <thread>      // ID-239: teste de concorrência do mutexFalantes_ (ID-143)
#include <atomic>
#include <chrono>

// ─── ID-226: cripto fake reversível para o round-trip de salvar/carregar embedding ──
//
// Cifra IDENTIDADE: criptografarTexto devolve os bytes UTF-8 do texto; descriptografar
// reconstrói o QString. É suficiente para exercitar salvarEmbeddingMedico/
// carregarEmbeddingMedico (que só precisam que cifra∘decifra == identidade) sem o custo
// e o keystore do AES-256-GCM real. NÃO é seguro — uso EXCLUSIVO de teste.
class CriptoFakeIdentidade : public ICriptografia {
public:
    void setChaveMestre(SecureString) override {}  // ID-231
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
        return {0.1f, 0.2f, 0.3f};  // não-vazio → exercita o cleanse no wrapper
    }
    float compararEmbeddings(const std::vector<float>&,
                             const std::vector<float>&) override { return 0.0f; }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override {
        return QStringLiteral("PACIENTE_1");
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
        s.remove(SK::kDiarizacaoMaxFalantes);  // ID-285: isola o teto entre testes
        s.sync();
    }

    // ─── ID-174: identificarFalante retorna ID opaco "MEDICO" (sem PII no banco) ──
    //
    // O ID-17 original fazia identificarFalante() devolver o nome configurado do
    // médico. Isso vazava o nome real (PII) para a coluna `falante` TEXT do SQLite
    // em claro. Com o ID-174, o método retorna sempre o ID sintético opaco "MEDICO"
    // (sem acento, estável); o alias_map (ID-16, cifrado) traduz "MEDICO" → nome real
    // só na exibição. Os testes abaixo asseguram que NENHUM nome real escapa, mesmo
    // com "doctor/nome_medico" configurado.

    /**
     * @brief ID-174 — Mesmo com nome configurado no QSettings, identificarFalante()
     * retorna o ID opaco "MEDICO" (nunca o nome real).
     */
    void atdd_nomeMedicoConfiguravelViaQSettings() {
        QSettings s;
        s.setValue("doctor/nome_medico", "Dr. Oliveira");
        s.sync();

        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QString resultado = motor.identificarFalante(embMedico);
        QCOMPARE(resultado, QString("MEDICO"));
        // Garante que o nome real NÃO vazou
        QVERIFY(resultado != QString("Dr. Oliveira"));
    }

    /**
     * @brief ID-174 — Sem configuração no QSettings, o médico ainda é "MEDICO" opaco.
     */
    void atdd_nomeMedicoPadraoEhMedico() {
        // init() já limpou "doctor/nome_medico"
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));
    }

    /**
     * @brief ID-174 — Trocar o nome em QSettings não muda o ID opaco retornado:
     * é sempre "MEDICO", antes e depois da configuração.
     */
    void tdd_nomeMedicoRefletidoDinamicamente() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        // Primeira chamada sem nome → ID opaco "MEDICO"
        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));

        // Configura nome real
        QSettings s;
        s.setValue("doctor/nome_medico", "Dra. Ana");
        s.sync();

        // Segunda chamada → continua "MEDICO" (o nome real NÃO escapa para o banco)
        QString resultado = motor.identificarFalante(embMedico);
        QCOMPARE(resultado, QString("MEDICO"));
        QVERIFY(resultado != QString("Dra. Ana"));
    }

    /**
     * @brief TDD ID-30 - Limite de falantes alem do medico.
     *
     * Ao atingir o teto de falantes desconhecidos, o proximo deve retornar
     * "Desconhecido" em vez de criar mais um PACIENTE.
     *
     * ID-285: o teto deixou de ser o literal 9 e passou a vir do QSettings
     * (kDiarizacaoMaxFalantes) lido em runtime. Como o default agora e 2, este
     * teste FIXA explicitamente o teto em 9 (kDiarizacaoMaxFalantesMax) para
     * preservar exatamente o cenario historico do ID-30.
     */
    void tdd_limiteNoveFalantes() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacao motor;

        // Cria 9 embeddings ortogonais (falantes distintos)
        for (int i = 0; i < 9; ++i) {
            std::vector<float> emb(9, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QString nome = motor.identificarFalante(emb);
            QCOMPARE(nome, QString("PACIENTE %1").arg(i + 1));
        }

        // 10o falante ortogonal: deve retornar "Desconhecido"
        std::vector<float> emb10(10, 0.0f);
        emb10[9] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb10), QString("Desconhecido"));
    }

    // === ID-285: teto de falantes configuravel via QSettings (lido em RUNTIME) ===
    //
    // O teto de falantes-pacientes distintos deixou de ser o literal 9 hardcoded e
    // passou a vir de kDiarizacaoMaxFalantes, lido NO MOMENTO da chamada (igual ao
    // padrao do nome do medico em ID-17). Valor ausente => default 2
    // (kDiarizacaoMaxFalantesDefault). Valor fora da faixa e clampado a [1, 9].

    /**
     * @brief ID-285 - Com a chave = 3, o 4o falante distinto vira "Desconhecido"
     * e os 3 primeiros recebem nomes validos (PACIENTE 1..3).
     */
    void tdd_limiteFalantesRespeitaQSettings() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 3);
        s.sync();

        MotorDiarizacao motor;

        // 3 embeddings ortogonais (falantes distintos) -> PACIENTE 1..3.
        for (int i = 0; i < 3; ++i) {
            std::vector<float> emb(4, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE %1").arg(i + 1));
        }

        // 4o falante ortogonal -> teto (3) atingido -> "Desconhecido".
        std::vector<float> emb4(4, 0.0f);
        emb4[3] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb4), QString("Desconhecido"));
    }

    /**
     * @brief ID-285 - Sem a chave gravada, vale o default 2
     * (kDiarizacaoMaxFalantesDefault): o 3o falante distinto vira "Desconhecido".
     */
    void tdd_limiteFalantesDefaultDois() {
        // init() ja removeu SK::kDiarizacaoMaxFalantes -> sem chave gravada.
        MotorDiarizacao motor;

        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};  // ortogonal
        std::vector<float> emb3 = {0.0f, 0.0f, 1.0f};  // ortogonal aos dois

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE 2"));
        // Teto default = 2 -> 3o falante distinto nao cabe.
        QCOMPARE(motor.identificarFalante(emb3), QString("Desconhecido"));
    }

    /**
     * @brief ID-285 - A leitura e em RUNTIME: mudar a chave entre chamadas reflete
     * sem recriar o motor (mesmo padrao do nome do medico em ID-17).
     *
     * Comeca com teto 1 (so o 1o paciente cabe; o 2o vira "Desconhecido"). Em seguida
     * sobe o teto para 2 SEM recriar o motor: o falante que antes era recusado passa a
     * ser aceito como PACIENTE 2 - prova de que o valor e relido a cada chamada.
     */
    void tdd_limiteFalantesLeRuntime() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 1);
        s.sync();

        MotorDiarizacao motor;

        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};  // ortogonal -> falante distinto

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
        // Teto 1 atingido -> o 2o falante distinto e recusado.
        QCOMPARE(motor.identificarFalante(emb2), QString("Desconhecido"));

        // Sobe o teto para 2 em runtime (sem recriar o motor).
        s.setValue(SK::kDiarizacaoMaxFalantes, 2);
        s.sync();

        // Agora o MESMO 2o falante passa a caber -> PACIENTE 2.
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE 2"));
    }

    /**
     * @brief ID-285 - Robustez: valor corrompido/fora da faixa e clampado a [1, 9].
     *
     * Grava um valor absurdo (1000) e abaixo do minimo (0). Em ambos os casos o motor
     * nao deve quebrar: 1000 e clampado a 9 (cabem 9 falantes; o 10o vira "Desconhecido")
     * e 0 e clampado a 1 (cabe 1 falante; o 2o vira "Desconhecido").
     */
    void tdd_limiteFalantesClampForaDaFaixa() {
        // Acima do maximo -> clamp para 9.
        {
            QSettings s;
            s.setValue(SK::kDiarizacaoMaxFalantes, 1000);
            s.sync();

            MotorDiarizacao motor;
            for (int i = 0; i < 9; ++i) {
                std::vector<float> emb(10, 0.0f);
                emb[static_cast<size_t>(i)] = 1.0f;
                QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE %1").arg(i + 1));
            }
            std::vector<float> emb10(10, 0.0f);
            emb10[9] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb10), QString("Desconhecido"));
        }

        // Abaixo do minimo (0) -> clamp para 1.
        {
            QSettings s;
            s.setValue(SK::kDiarizacaoMaxFalantes, 0);
            s.sync();

            MotorDiarizacao motor;
            std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
            std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};
            QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
            QCOMPARE(motor.identificarFalante(emb2), QString("Desconhecido"));
        }
    }

    // ─── Inicialização ────────────────────────────────────────────────────────

    void tdd_InicializacaoSemModelo() {
        MotorDiarizacao motor;  // legado (deprecado, ID-288/F5) — segue lendo ecapa-tdnn.onnx
        // Sem o arquivo de modelo presente → deve retornar false
        QVERIFY(!motor.inicializar());
    }

    // ─── compararEmbeddings ──────────────────────────────────────────────────

    void tdd_CompararIdenticos() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Produto interno de um vetor unitário consigo mesmo = 1.0
        QCOMPARE(motor.compararEmbeddings(emb, emb), 1.0f);
    }

    void tdd_CompararOrtogonais() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};
        // Produto interno = 0 → sem similaridade
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void tdd_CompararOpostos() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {-1.0f, 0.0f, 0.0f};
        // Produto interno = -1 → clampado a -1.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), -1.0f);
    }

    void tdd_CompararVazios() {
        MotorDiarizacao motor;
        QCOMPARE(motor.compararEmbeddings({}, {}), 0.0f);
    }

    void tdd_CompararTamanhosDiferentes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f};
        std::vector<float> emb2 = {1.0f, 0.0f, 0.0f};
        // Tamanhos diferentes → 0.0
        QCOMPARE(motor.compararEmbeddings(emb1, emb2), 0.0f);
    }

    void tdd_CompararSimilaridadeParcial() {
        MotorDiarizacao motor;
        // Vetores diagonais normalizados: [1/√2, 1/√2] vs [1, 0]
        const float inv_sqrt2 = 1.0f / std::sqrt(2.0f);
        std::vector<float> emb1 = {inv_sqrt2, inv_sqrt2};
        std::vector<float> emb2 = {1.0f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        // Similaridade = cos(45°) ≈ 0.707
        QVERIFY(std::fabs(sim - inv_sqrt2) < 0.001f);
    }

    void tdd_CompararResultadoClampado() {
        MotorDiarizacao motor;
        // Resultado deve estar sempre em [-1.0, 1.0]
        std::vector<float> emb1 = {0.9f, 0.1f, 0.0f};
        std::vector<float> emb2 = {0.9f, 0.1f, 0.0f};
        float sim = motor.compararEmbeddings(emb1, emb2);
        QVERIFY(sim >= -1.0f && sim <= 1.0f);
    }

    // ─── identificarFalante ───────────────────────────────────────────────────

    void tdd_IdentificarFalanteVazio() {
        MotorDiarizacao motor;
        // Embedding vazio → Desconhecido
        QCOMPARE(motor.identificarFalante({}), QString("Desconhecido"));
    }

    void tdd_IdentificarNovoPaciente() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        // Primeiro falante desconhecido → PACIENTE 1
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_IdentificarFalanteReconhecido() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};
        motor.identificarFalante(emb); // Registra como PACIENTE 1
        // Mesmo embedding → reconhece o mesmo falante
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_IdentificarDoisPacientes() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f}; // ortogonal → diferente

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE 2"));
    }

    void tdd_IdentificarMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        // Mesmo embedding do médico → similaridade 1.0 > THRESHOLD_MEDICO (0.85) →
        // ID opaco "MEDICO" (ID-174: nunca o nome real na coluna `falante`).
        QCOMPARE(motor.identificarFalante(embMedico), QString("MEDICO"));
    }

    void tdd_MedicoNaoConfundidoComPaciente() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        std::vector<float> embPaciente = {0.0f, 1.0f, 0.0f}; // ortogonal

        motor.registrarMedico(embMedico);

        // Paciente diferente → NÃO é o médico (ID-174: ID opaco "MEDICO")
        QString falante = motor.identificarFalante(embPaciente);
        QVERIFY(falante != QString("MEDICO"));
    }

    /**
     * @brief ID-174 — identificarFalante() devolve um ID sintético OPACO para o médico.
     *
     * Registra o médico com um nome real configurado e confirma que o retorno é
     * exatamente "MEDICO" (sem acento), nunca o nome real nem "MÉDICO" acentuado.
     * Garante que a coluna `falante` TEXT do SQLite não recebe PII em claro.
     */
    void tdd_identificarFalanteRetornaIdOpacoMedico() {
        QSettings s;
        s.setValue("doctor/nome_medico", "Dr. Teste Real");
        s.sync();

        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        QString resultado = motor.identificarFalante(embMedico);

        QCOMPARE(resultado, QString("MEDICO"));
        QVERIFY(resultado != QString("Dr. Teste Real")); // nome real não vaza
        QVERIFY(resultado != QString::fromUtf8("MÉDICO")); // nem o rótulo acentuado legado
    }

    // ─── registrarMedico ─────────────────────────────────────────────────────

    void tdd_RegistrarMedicoSubstituiAnterior() {
        MotorDiarizacao motor;
        std::vector<float> medico1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> medico2 = {0.0f, 1.0f, 0.0f};

        motor.registrarMedico(medico1);
        motor.registrarMedico(medico2); // Substitui

        // Agora medico2 é reconhecido como o médico → ID opaco "MEDICO" (ID-174)
        QCOMPARE(motor.identificarFalante(medico2), QString("MEDICO"));
    }

    // ─── reset ───────────────────────────────────────────────────────────────

    void tdd_ResetLimpaFalantes() {
        MotorDiarizacao motor;
        std::vector<float> emb = {1.0f, 0.0f, 0.0f};

        motor.identificarFalante(emb); // Registra PACIENTE 1
        motor.reset();

        // Após reset, mesmo embedding é novamente PACIENTE 1 (não PACIENTE 2)
        QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE 1"));
    }

    void tdd_ResetMultiplosResets() {
        MotorDiarizacao motor;
        std::vector<float> emb1 = {1.0f, 0.0f, 0.0f};
        std::vector<float> emb2 = {0.0f, 1.0f, 0.0f};

        motor.identificarFalante(emb1);
        motor.identificarFalante(emb2);
        motor.reset();
        motor.reset(); // Segundo reset não deve crashar

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE 1"));
    }

    /**
     * @brief TDD ID-175 — reset() zera (OPENSSL_cleanse) e remove os embeddings
     * biométricos dos falantes da sessão.
     *
     * O estado interno (pimpl_->falantes) não é exposto, então validamos o efeito
     * pelo comportamento externo: após registrar DOIS pacientes distintos e chamar
     * reset(), a coleção de falantes deve estar vazia (size()==0) — comprovado porque
     * ambos os slots reiniciam (cada paciente, na ordem em que reaparece, recebe de
     * novo "PACIENTE 1" e "PACIENTE 2"). Se reset() não tivesse esvaziado a lista, o
     * próximo embedding distinto seria "PACIENTE 3". Exercita o caminho onde
     * zeroarVetorFloat roda sobre cada embedding antes de falantes.clear().
     *
     * Nota: não registra médico de propósito — assim o teste independe do formato do
     * ID do médico ("MEDICO"/"MÉDICO"), alterado por outro fix (ID-174) em paralelo.
     */
    void tdd_resetZeraFalantesEmbeddings() {
        MotorDiarizacao motor;
        std::vector<float> embA = {1.0f, 0.0f, 0.0f};
        std::vector<float> embB = {0.0f, 1.0f, 0.0f}; // ortogonal → falante distinto

        QCOMPARE(motor.identificarFalante(embA), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(embB), QString("PACIENTE 2"));

        motor.reset(); // zera + remove os 2 embeddings → falantes.size() == 0

        // Coleção vazia: a contagem de slots reinicia do zero para AMBOS os pacientes.
        QCOMPARE(motor.identificarFalante(embA), QString("PACIENTE 1"));
        QCOMPARE(motor.identificarFalante(embB), QString("PACIENTE 2"));
    }

    void tdd_ResetNaoAffetaMedico() {
        MotorDiarizacao motor;
        std::vector<float> embMedico = {1.0f, 0.0f, 0.0f};
        motor.registrarMedico(embMedico);

        motor.reset(); // Reset limpa pacientes mas...
        // Verificar comportamento: reset() limpa pimpl_->falantes mas não embeddingMedico
        // O médico deve ainda ser reconhecido após reset de pacientes → ID opaco "MEDICO"
        QString falante = motor.identificarFalante(embMedico);
        QCOMPARE(falante, QString("MEDICO"));
    }

    // ─── ID-239: regressão de concorrência do mutexFalantes_ (ID-143) ──────────

    /**
     * @brief ID-239 — Regressão do mutexFalantes_ (ID-143). Sob acesso concorrente,
     * identificarFalante()/registrarMedico()/reset() não devem corromper o estado
     * compartilhado (embeddingMedico + falantes).
     *
     * O ID-143 adicionou mutexFalantes_ em MotorDiarizacao::Impl, mas
     * test_motor_diarizacao é single-thread: remover o lock_guard passaria
     * despercebido. Aqui 8 threads martelam os 3 métodos em paralelo; sem o lock,
     * o push_back de identificarFalante (realoca o vector) concorrendo com a
     * iteração/clear de reset invalida iteradores/ponteiros → SIGSEGV ou heap
     * corruption sob 8×20 iterações.
     *
     * ID-239: regressão do mutexFalantes_ (ID-143). Sem TSan: testa ausência de crash.
     * Para verificação formal de race, buildar com -fsanitize=thread.
     */
    void tdd_concorrenciaIdentificarRegistrarReset() {
        MotorDiarizacao motor;
        // inicializar() retorna false sem o modelo ONNX (esperado) — não afeta o
        // teste: identificarFalante/registrarMedico/reset operam sobre estado em RAM
        // protegido pelo mutex, independente do session ONNX.
        motor.inicializar();

        constexpr int N_THREADS = 8;
        constexpr int ITERACOES = 20;

        // Embeddings dummy FIXOS (não usar extrairEmbedding: requer modelo).
        // Dois vetores distintos para exercitar tanto o caminho do médico
        // (registrarMedico) quanto a criação/match de falantes.
        const std::vector<float> embA(64, 0.5f);
        std::vector<float> embB(64, 0.5f);
        embB[0] = -0.5f; // diverge de embA → caminho de falante distinto

        std::atomic<bool> abortou{false};

        auto corpo = [&](int tid) {
            try {
                for (int i = 0; i < ITERACOES; ++i) {
                    // Sempre lê (caminho mais quente: itera/escreve `falantes`).
                    motor.identificarFalante(embA);
                    motor.identificarFalante(embB);
                    // Alterna registrarMedico e reset entre as threads para
                    // sobrepor escrita de embeddingMedico com clear de falantes.
                    if ((tid + i) % 2 == 0) {
                        motor.registrarMedico(embA);
                    } else {
                        motor.reset();
                    }
                }
            } catch (...) {
                // Qualquer exceção sob concorrência = falha (estado inconsistente).
                abortou.store(true);
            }
        };

        std::vector<std::thread> threads;
        threads.reserve(N_THREADS);
        for (int t = 0; t < N_THREADS; ++t) {
            threads.emplace_back(corpo, t);
        }

        // Join com guarda de tempo: se passar de 5s, há deadlock (regressão grave
        // do locking). std::thread não tem join com timeout nativo — medimos o
        // tempo de parede ao redor dos joins e falhamos se estourar.
        const auto inicio = std::chrono::steady_clock::now();
        for (auto& th : threads) {
            if (th.joinable()) th.join();
        }
        const auto decorrido = std::chrono::steady_clock::now() - inicio;

        QVERIFY(!abortou.load()); // nenhuma thread lançou exceção
        QVERIFY2(decorrido < std::chrono::seconds(5),
                 "join estourou 5s — possível deadlock no mutexFalantes_");
        // Chegar aqui sem SIGSEGV/abort já comprova que o lock serializou os acessos.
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
        const QString caminho = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                                + "/embedding_medico.enc";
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
        const QString legado   = dir + "/embedding_medico_LEGADO.enc";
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
        a[0] = 1.0f; b[1] = 1.0f; // ortogonais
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
        const QString modelo =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
            + "/models/diarizacao.onnx";
        const bool carregado = ge.inicializarONNX(modelo);

        // Frame de 1s @ 16kHz mono (não-silêncio para exercitar o front-end mel).
        IAudioFrame frame{std::vector<float>(16000, 0.1f), 16000, 1};
        auto v = ge.extrairEmbedding(frame);

        // Contrato de dimensão observável: vazio, 192 (ECAPA) ou 512 (variante/stub).
        QVERIFY(v.empty() || v.size() == 192 || v.size() == 512);

        if (!carregado) {
            // Modo stub determinístico: 512 zeros (compatível com ID-164).
            QCOMPARE(v.size(), static_cast<size_t>(512));
            QVERIFY(ge.similaridade(v, v) <= 1.0f + 1e-3f);  // não crasha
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
        QVERIFY(!ge.inicializarONNX(QString()));  // path vazio também é não-fatal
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
    // (greedy com âncora no médico) opera sobre embeddings em RAM. Estes testes fixam
    // o contrato observável: inicialização não-fatal, classificação por threshold e
    // limite de 9 pacientes. Espelha a semântica de MotorDiarizacao (ID-10/ID-143),
    // mas com os IDs no formato "PACIENTE_N" (underscore, ID-142).

    /**
     * @brief ID-142 — inicializar() é não-fatal mesmo sem nenhum .onnx presente.
     *
     * Diferente de MotorDiarizacao::inicializar() (que reprova a ausência do ECAPA com
     * false), o orquestrador retorna true em modo degradado: o GerenciadorEmbeddings
     * stub ainda responde e a identificação em RAM funciona. Garante que o pipeline
     * (que injeta o modelo via Wizard) não trava sem o arquivo no disco de teste.
     */
    void tdd_motorPyannoteCppInicializaSemModelos() {
        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());  // fallback degradado, sem crash
    }

    /**
     * @brief ID-142 — Classificação com âncora no médico: similaridade alta → "MEDICO",
     * baixa → novo "PACIENTE_1".
     *
     * Usa embeddings 512-dim L2-normalizados manuais (não depende de modelo ONNX):
     *   - e0 = {1,0,...} registrado como médico; sim(e0,e0)=1.0 > 0.85 → "MEDICO".
     *   - v com cos ≈ 0.90 ao médico → ainda "MEDICO".
     *   - w com cos ≈ 0.50 ao médico → abaixo de 0.70 → cria "PACIENTE_1".
     */
    void tdd_motorPyannoteCppIdentificaMediano() {
        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // Médico = base canônica e0 (512-dim, unitário L2).
        std::vector<float> embMedico(512, 0.0f);
        embMedico[0] = 1.0f;
        motor.registrarMedico(embMedico);

        // sim ≈ 0.90 com o médico: vetor unitário [0.90, sqrt(1-0.81), 0, ...].
        std::vector<float> embAlto(512, 0.0f);
        embAlto[0] = 0.90f;
        embAlto[1] = std::sqrt(1.0f - 0.90f * 0.90f);  // norma L2 = 1
        QCOMPARE(motor.identificarFalante(embAlto), QString("MEDICO"));

        // sim ≈ 0.50 com o médico: unitário [0.50, sqrt(1-0.25), 0, ...] → abaixo de 0.70.
        std::vector<float> embBaixo(512, 0.0f);
        embBaixo[0] = 0.50f;
        embBaixo[1] = std::sqrt(1.0f - 0.50f * 0.50f);
        QCOMPARE(motor.identificarFalante(embBaixo), QString("PACIENTE_1"));
    }

    // ─── ID-293a: política de overflow CLÍNICO (teto = AVISO, NÃO corte) ───────────
    //
    // INVARIANTE CLÍNICA (decisão do líder 2026-06-05, NÃO-negociável): num prontuário
    // NUNCA se absorve a fala no falante mais próximo ("chute") e NUNCA "Desconhecido"
    // para uma voz real. Toda voz não-reconhecida vira um novo PACIENTE_N RASTREÁVEL,
    // MESMO além do teto configurado. O teto (kDiarizacaoMaxFalantes) deixou de CORTAR e
    // passou a ser apenas LIMIAR DE AVISO. Estes testes provam:
    //   1. estourar o teto cria um falante NOVO rastreável (não absorve);
    //   2. o aviso de teto (estado consultável + callback) dispara nesse momento;
    //   3. dentro do teto, o comportamento (match greedy + criação sequencial) é o mesmo.
    // Os testes anteriores (ID-142/ID-285) que afirmavam absorção foram REESCRITOS aqui:
    // a absorção era a violação que o ID-293a corrige.

    /**
     * @brief ID-293a — Estourar o teto cria um PACIENTE_N RASTREÁVEL (não absorve).
     *
     * Com teto = 9 e 10 embeddings ortogonais distintos (e0..e9, baixa similaridade entre
     * si), o 10º falante vira "PACIENTE_10" — não é absorvido em nenhum PACIENTE_1..9.
     */
    void tdd_motorPyannoteCppOverflowCriaFalanteRastreavel() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        // Médico ortogonal a todos os pacientes (e511) para isolar o caminho de criação.
        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        // 9 pacientes ortogonais (e0..e8) → PACIENTE_1..PACIENTE_9 (dentro do teto).
        for (int i = 0; i < 9; ++i) {
            std::vector<float> emb(512, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE_%1").arg(i + 1));
        }
        QVERIFY2(!motor.tetoFoiExcedido(), "dentro do teto não há aviso de overflow");

        // 10º falante ortogonal (e9): ALÉM do teto → cria PACIENTE_10 rastreável,
        // NUNCA é absorvido em um slot existente.
        std::vector<float> emb10(512, 0.0f);
        emb10[9] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb10), QString("PACIENTE_10"));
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
            cbTeto  = teto;
        });

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        // 2 falantes ortogonais (dentro do teto): nenhum aviso.
        for (int i = 0; i < 2; ++i) {
            std::vector<float> emb(512, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            QCOMPARE(motor.identificarFalante(emb), QString("PACIENTE_%1").arg(i + 1));
        }
        QVERIFY2(!motor.tetoFoiExcedido(), "sem aviso enquanto dentro do teto");
        QCOMPARE(cbVezes, 0);

        // 3º falante ortogonal (1º além do teto = 2): cria PACIENTE_3 e ACENDE o aviso.
        std::vector<float> emb3(512, 0.0f);
        emb3[2] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb3), QString("PACIENTE_3"));
        QVERIFY2(motor.tetoFoiExcedido(), "estado consultável deve sinalizar overflow");
        QCOMPARE(cbVezes, 1);
        QCOMPARE(cbTotal, 3);  // total atual de falantes
        QCOMPARE(cbTeto, 2);   // teto configurado

        // 4º falante: callback dispara de novo (atualiza a contagem na UI); estado segue true.
        std::vector<float> emb4(512, 0.0f);
        emb4[3] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb4), QString("PACIENTE_4"));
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

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        // e0 → PACIENTE_1; repetir e0 → match greedy devolve PACIENTE_1 (não cria novo).
        std::vector<float> emb1(512, 0.0f);
        emb1[0] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE_1"));
        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE_1"));

        // e1 distinto → PACIENTE_2 (criação sequencial).
        std::vector<float> emb2(512, 0.0f);
        emb2[1] = 1.0f;
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE_2"));

        QCOMPARE(motor.totalFalantesCriados(), 2);
        QVERIFY2(!motor.tetoFoiExcedido(), "2 falantes com teto 3: sem overflow");
    }

    /**
     * @brief ID-293a — Leitura em RUNTIME do teto: começa com teto 1; o 2º falante
     * distinto JÁ vira PACIENTE_2 rastreável (não é mais absorvido) e acende o aviso.
     * Subir o teto depois apenas silencia avisos futuros — o falante já existe.
     */
    void tdd_motorPyannoteCppOverflowLeRuntime() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 1);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        std::vector<float> emb1(512, 0.0f);
        emb1[0] = 1.0f;
        std::vector<float> emb2(512, 0.0f);
        emb2[1] = 1.0f;  // ortogonal

        QCOMPARE(motor.identificarFalante(emb1), QString("PACIENTE_1"));
        QVERIFY(!motor.tetoFoiExcedido());

        // Teto 1 já está cheio → o 2º falante distinto vira PACIENTE_2 rastreável
        // (ID-293a: NÃO é mais absorvido em PACIENTE_1) e acende o aviso.
        QCOMPARE(motor.identificarFalante(emb2), QString("PACIENTE_2"));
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
     * Cria PACIENTE_1 (eA) e PACIENTE_2 (eB) ortogonais. Funde PACIENTE_2 → PACIENTE_1.
     * Na fala seguinte, eB deve casar em PACIENTE_1 (multi-embedding) — NÃO recriar um
     * PACIENTE_N (não ressuscita). PACIENTE_2 some da lista.
     */
    void tdd_motorPyannoteCppFundirFalantesNaoRessuscita() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();

        MotorDiarizacaoPyannoteCpp motor;
        QVERIFY(motor.inicializar());

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        std::vector<float> eA(512, 0.0f); eA[0] = 1.0f;  // → PACIENTE_1
        std::vector<float> eB(512, 0.0f); eB[1] = 1.0f;  // ortogonal → PACIENTE_2
        QCOMPARE(motor.identificarFalante(eA), QString("PACIENTE_1"));
        QCOMPARE(motor.identificarFalante(eB), QString("PACIENTE_2"));
        QCOMPARE(motor.totalFalantesCriados(), 2);

        // Funde PACIENTE_2 (origem) → PACIENTE_1 (destino).
        motor.fundirFalantes("PACIENTE_2", "PACIENTE_1");

        // PACIENTE_2 sumiu da lista; sobra 1 slot.
        QCOMPARE(motor.totalFalantesCriados(), 1);

        // A fala que ANTES era PACIENTE_2 (eB) agora casa em PACIENTE_1 (multi-embedding):
        // NÃO ressuscita um PACIENTE_2 nem cria um PACIENTE_3.
        QCOMPARE(motor.identificarFalante(eB), QString("PACIENTE_1"));
        // E a voz original do destino (eA) segue casando em PACIENTE_1.
        QCOMPARE(motor.identificarFalante(eA), QString("PACIENTE_1"));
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

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        std::vector<float> eA(512, 0.0f); eA[0] = 1.0f;
        QCOMPARE(motor.identificarFalante(eA), QString("PACIENTE_1"));

        // origem inexistente → no-op (não remove nada, não lança).
        motor.fundirFalantes("PACIENTE_99", "PACIENTE_1");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        // destino inexistente → no-op (não remove a origem sem destino p/ acolher).
        motor.fundirFalantes("PACIENTE_1", "PACIENTE_99");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        // origem == destino → no-op.
        motor.fundirFalantes("PACIENTE_1", "PACIENTE_1");
        QCOMPARE(motor.totalFalantesCriados(), 1);
        QCOMPARE(motor.identificarFalante(eA), QString("PACIENTE_1"));
    }

    /**
     * @brief ID-293c — removerFalante tira o slot da lista; a voz removida vira um
     * NOVO PACIENTE_N na fala seguinte (o slot não é mais reconhecido).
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

        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        motor.registrarMedico(embMedico);

        std::vector<float> eA(512, 0.0f); eA[0] = 1.0f;
        std::vector<float> eB(512, 0.0f); eB[1] = 1.0f;
        QCOMPARE(motor.identificarFalante(eA), QString("PACIENTE_1"));
        QCOMPARE(motor.identificarFalante(eB), QString("PACIENTE_2"));
        QCOMPARE(motor.totalFalantesCriados(), 2);

        // Remove PACIENTE_1 (ex.: ruído). Some da lista.
        motor.removerFalante("PACIENTE_1");
        QCOMPARE(motor.totalFalantesCriados(), 1);

        // eA não é mais reconhecido → cria um novo PACIENTE_N (numerado pelo size+1).
        const QString novo = motor.identificarFalante(eA);
        QVERIFY2(novo != QString("PACIENTE_1") || motor.totalFalantesCriados() == 2,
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
        motor.removerFalante("PACIENTE_1");
        QCOMPARE(motor.totalFalantesCriados(), 0);
    }

    // ─── ID-112: DiarizacaoAsync (wrapper async paralelo ao STT + fallback) ────────

    /**
     * @brief ID-112 — Fallback: motor de diarização ausente (nullptr) ⇒ o QFuture
     * resolve para "MEDICO" sem extrair embedding.
     *
     * Garante a degradação graciosa: quando IMotorDiarizacao não está disponível, o
     * pipeline não falha — atribui a fala ao médico. waitForFinished() bloqueia até a
     * tarefa do thread pool concluir.
     */
    void tdd_diarizacaoAsyncSemMotorRetornaMedico() {
        QFuture<QString> f = DiarizacaoAsync::iniciarAsync(nullptr, IAudioFrame{});
        f.waitForFinished();
        QCOMPARE(f.result(), QStringLiteral("MEDICO"));
    }

    /**
     * @brief ID-112 — Com motor presente: extrai embedding + identifica em thread pool,
     * devolvendo o falante do motor ("PACIENTE_1" no fake).
     *
     * Exercita o caminho completo (extract → identify → OPENSSL_cleanse do embedding)
     * em paralelo, provando que o wrapper repassa fielmente o resultado da porta.
     */
    void tdd_diarizacaoAsyncComFakeMotorRetornaFalante() {
        FakeMotorDiarizacao fake;
        IAudioFrame frame{{0.1f, 0.2f, 0.3f}, 16000, 1};
        auto f = DiarizacaoAsync::iniciarAsync(&fake, std::move(frame));
        f.waitForFinished();
        QCOMPARE(f.result(), QStringLiteral("PACIENTE_1"));
    }
};

QTEST_GUILESS_MAIN(TestMotorDiarizacao)
#include "test_motor_diarizacao.moc"
