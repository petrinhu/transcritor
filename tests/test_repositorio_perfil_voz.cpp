/**
 * @file test_repositorio_perfil_voz.cpp
 * @brief Testes de RepositorioPerfilVoz (W-M3/T3) — repositório NOVO e dedicado
 *        do perfil de voz do médico (decisão Q-B=B1: NÃO reusa a persistência
 *        legada de GerenciadorEmbeddings).
 *
 * Cobertura: round-trip salvar/carregar com dim arbitrária, permissão 0600,
 * arquivo ausente, blob adulterado (autenticação AES-GCM), revogar()
 * idempotente, expirado() (retenção compartilhada com o legado), e
 * fail-secure de salvar() sem cripto disponível.
 *
 * ATENÇÃO: esta suíte NUNCA chama ChaveMestra::doProcesso() — todos os testes
 * injetam um ICriptografia* fake explícito no construtor de RepositorioPerfilVoz.
 * Isso evita dois problemas: (1) o once_flag process-wide de doProcesso()
 * tornaria "cripto indisponível" não-determinístico dentro do mesmo binário de
 * teste; (2) numa máquina de dev com KWallet/Secret Service vivo, doProcesso()
 * gravaria/geraria uma chave no keystore REAL do SO — poluição fora do repo.
 */

#include "backend/repositorio_perfil_voz.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/perfil_voz.hpp"
#include "utils/settings_keys.hpp"
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QSettings>
#include <QStandardPaths>
#include <QtTest>

namespace {

// ─── Cripto fake reversível (round-trip determinístico, sem keystore real) ────
// Cifra IDENTIDADE: mesmo padrão de tests/test_motor_diarizacao.cpp
// (CriptoFakeIdentidade) — suficiente pra provar que salvar∘carregar == identidade
// sem o custo/dependência do AES-256-GCM real. NÃO é seguro — uso EXCLUSIVO de teste.
class CriptoFakeIdentidade : public ICriptografia {
public:
    void setChaveMestre(SecureString) override {}
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString& texto) override {
        return texto.toUtf8();
    }
    std::expected<SecureString, ErroCripto> descriptografarTexto(const QByteArray& dados) override {
        return SecureString(dados.constData(), static_cast<size_t>(dados.size()));
    }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override {
        return {};
    }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override {
        return QByteArray{};
    }
};

// ─── Cripto fake "indisponível" — toda operação falha ─────────────────────────
// Representa o cenário keyring-fora (ChaveMestra::doProcesso() vazio na produção):
// salvar() deve recusar gravar plaintext e retornar erro, SEM criar o arquivo.
class CriptoFakeIndisponivel : public ICriptografia {
public:
    void setChaveMestre(SecureString) override {}
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString&) override {
        return std::unexpected(ErroCripto::ChaveInvalida);
    }
    std::expected<SecureString, ErroCripto> descriptografarTexto(const QByteArray&) override {
        return std::unexpected(ErroCripto::ChaveInvalida);
    }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override {
        return std::unexpected(ErroCripto::ChaveInvalida);
    }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override {
        return std::unexpected(ErroCripto::ChaveInvalida);
    }
};

// Path canônico derivado da MESMA convenção interna (AppConfigLocation), padrão
// já usado em tests/test_motor_diarizacao.cpp para o embedding_medico.enc legado.
QString caminhoPerfilVozTeste() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
           "/perfil_voz_medico.enc";
}

} // namespace

class TestRepositorioPerfilVoz : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
        // Isola QSettings E QStandardPaths — o I/O deste teste nunca toca ~/.config real.
        QStandardPaths::setTestModeEnabled(true);
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    }

    void init() {
        // Estado limpo entre testes: remove o arquivo e a âncora de retenção.
        QFile::remove(caminhoPerfilVozTeste());
        QSettings s;
        s.remove(SK::kPerfilVozDataCriacao);
        s.remove(SK::kEmbeddingRetencaoDias);
        s.sync();
    }

    /**
     * @brief Round-trip salvar→carregar com dim ARBITRÁRIA (não hardcoda 192 de
     *        produção) — prova que embedding/dim/modelo sobrevivem intactos.
     */
    void tdd_salvarCarregarRoundTrip() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil;
        perfil.embedding = {0.1f, -0.2f, 0.3f, 0.0f, 12.5f}; // dim arbitrária = 5
        perfil.dim = static_cast<int>(perfil.embedding.size());
        perfil.modeloEmbedding = "modelo-teste-arbitrario";

        auto r = repo.salvar(perfil);
        QVERIFY(r.has_value());

        auto lido = repo.carregar();
        QVERIFY(lido.has_value());
        QCOMPARE(lido->dim, perfil.dim);
        QCOMPARE(lido->modeloEmbedding, perfil.modeloEmbedding);
        QCOMPARE(lido->embedding, perfil.embedding);
    }

    /// dim maior (256) — garante que o formato não está implicitamente acoplado
    /// a nenhum tamanho fixo de produção (192 CAM++ ou qualquer outro).
    void tdd_salvarCarregarRoundTripDimGrande() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil;
        perfil.embedding.resize(256);
        for (int i = 0; i < 256; ++i)
            perfil.embedding[i] = static_cast<float>(i) * 0.01f;
        perfil.dim = 256;
        perfil.modeloEmbedding = "modelo-256d";

        QVERIFY(repo.salvar(perfil).has_value());
        auto lido = repo.carregar();
        QVERIFY(lido.has_value());
        QCOMPARE(lido->embedding, perfil.embedding);
    }

    /// LGPD art. 11 / CWE-732: o template biométrico não pode ser legível por
    /// outros usuários do sistema.
    void tdd_arquivoGravadoComPermissao0600() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil{{1.0f, 2.0f}, 2, "modelo-x"};
        QVERIFY(repo.salvar(perfil).has_value());

        // Padrão canônico do projeto (tests/test_wav_writer.cpp): testFlag
        // explícito, não QCOMPARE contra o QFlags inteiro (evita falso-negativo
        // por bits extras que o SO/umask possa reportar fora dos 6 checados).
        const QFileDevice::Permissions perms = QFile::permissions(caminhoPerfilVozTeste());
        QVERIFY2(perms.testFlag(QFileDevice::ReadOwner), "dono deve poder ler");
        QVERIFY2(perms.testFlag(QFileDevice::WriteOwner), "dono deve poder escrever");
        QVERIFY2(!perms.testFlag(QFileDevice::ReadGroup), "grupo NÃO deve ler (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::WriteGroup), "grupo NÃO deve escrever (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::ReadOther), "outros NÃO devem ler (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::WriteOther), "outros NÃO devem escrever (0600)");
    }

    /// Arquivo ausente é estado ESPERADO (primeiro uso, sem médico calibrado
    /// ainda) — não é erro, carregar() devolve nullopt silenciosamente.
    void tdd_carregarSemArquivoRetornaNullopt() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);
        QVERIFY(!QFile::exists(caminhoPerfilVozTeste()));
        QVERIFY(!repo.carregar().has_value());
    }

    /**
     * @brief 1 byte adulterado no blob em disco ⇒ carregar() devolve nullopt
     *        (fail-secure), nunca lixo desserializado.
     *
     * Com a cripto REAL (AES-256-GCM), a tag de autenticação já rejeitaria o
     * blob em descriptografarTexto(). O fake de identidade não tem essa camada
     * (não é cripto de verdade) — aqui a corrupção é pega pela camada seguinte,
     * o guard de magic/formato de desserializarBloco(); o resultado observável
     * (nullopt) é o mesmo, e é o que importa pro contrato de carregar().
     */
    void tdd_carregarBlobAdulteradoRetornaNullopt() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil{{1.0f, 2.0f, 3.0f}, 3, "modelo-y"};
        QVERIFY(repo.salvar(perfil).has_value());

        {
            QFile arquivo(caminhoPerfilVozTeste());
            QVERIFY(arquivo.open(QIODevice::ReadWrite));
            QByteArray dados = arquivo.readAll();
            QVERIFY(!dados.isEmpty());
            dados[0] = dados[0] ^ 0xFF; // corrompe 1 byte
            arquivo.seek(0);
            arquivo.write(dados);
            arquivo.close();
        }

        QVERIFY(!repo.carregar().has_value());
    }

    /// Fail-secure (ID-146): sem cripto disponível, salvar() recusa gravar
    /// plaintext e NÃO cria o arquivo.
    void tdd_salvarSemCriptoDisponivelFailSecure() {
        CriptoFakeIndisponivel cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil{{1.0f}, 1, "modelo-z"};
        auto r = repo.salvar(perfil);
        QVERIFY(!r.has_value());
        QVERIFY(!QFile::exists(caminhoPerfilVozTeste()));
    }

    /// revogar() remove o arquivo + a âncora de retenção, e é idempotente
    /// (segunda chamada sem arquivo persistido não deve errar/crashar).
    void tdd_revogarRemoveArquivoEIdempotente() {
        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);

        PerfilVoz perfil{{1.0f, 2.0f}, 2, "modelo-w"};
        QVERIFY(repo.salvar(perfil).has_value());
        QVERIFY(QFile::exists(caminhoPerfilVozTeste()));

        QSettings s;
        QVERIFY(!s.value(SK::kPerfilVozDataCriacao).toString().isEmpty());

        repo.revogar();
        QVERIFY(!QFile::exists(caminhoPerfilVozTeste()));
        QVERIFY(s.value(SK::kPerfilVozDataCriacao).toString().isEmpty());

        repo.revogar(); // idempotente — não deve crashar nem falhar silenciosamente
        QVERIFY(!QFile::exists(caminhoPerfilVozTeste()));
    }

    /// Retenção 0 (default seguro, MESMA chave do legado) ⇒ nunca expira.
    void tdd_expiradoRetencaoZeroNuncaExpira() {
        QSettings s;
        s.setValue(SK::kPerfilVozDataCriacao,
                   QDateTime::currentDateTime().addDays(-3650).toString(Qt::ISODate));
        s.setValue(SK::kEmbeddingRetencaoDias, 0);
        s.sync();

        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);
        QVERIFY(!repo.expirado());
    }

    /// Sem data de criação registrada (perfil nunca salvo) ⇒ não expirado
    /// (fail-secure: não há relógio de retenção para avaliar).
    void tdd_expiradoSemDataNaoExpira() {
        QSettings s;
        s.setValue(SK::kEmbeddingRetencaoDias, 30);
        s.sync();

        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);
        QVERIFY(!repo.expirado());
    }

    /// Retenção vencida (data de criação além do prazo) ⇒ expirado() == true.
    void tdd_expiradoRetencaoVencida() {
        QSettings s;
        s.setValue(SK::kPerfilVozDataCriacao,
                   QDateTime::currentDateTime().addDays(-10).toString(Qt::ISODate));
        s.setValue(SK::kEmbeddingRetencaoDias, 5);
        s.sync();

        CriptoFakeIdentidade cripto;
        RepositorioPerfilVoz repo(&cripto);
        QVERIFY(repo.expirado());
    }
};

QTEST_MAIN(TestRepositorioPerfilVoz)
#include "test_repositorio_perfil_voz.moc"
