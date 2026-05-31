#include <QtTest/QtTest>
#include <QCoreApplication>

#include "app/app_bootstrap.hpp"
#include "foundation/IFoundation.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "backend/resolvedor_chave_mestra.hpp"

/**
 * @file test_app_bootstrap.cpp
 * @brief TDD do AppBootstrap (W5 ID-185 Fase 1) — composition root extraído.
 *
 * O AppBootstrap concentra a montagem de infraestrutura (Foundation + engines,
 * banco SQLite, cache de alias, dicionário, criptografia de backup, formatadores)
 * que antes morava no construtor da JanelaPrincipal. A janela passa a receber tudo
 * por injeção via ponteiros NÃO-owning.
 *
 * NOTA DE AMBIENTE (keyring): montar() resolve a chave-mestra via
 * ChaveMestra::doProcesso() (keystore do SO, D-Bus) e abre o banco cifrado. Na
 * estação de desenvolvimento (KWallet/Secret Service vivos) isso sucede e
 * montar() retorna true. Em CI estritamente headless e sem keyring,
 * doProcesso() devolve QString() vazio (fail-secure) e o banco não abre — nesse
 * caso o teste que exige sucesso de banco faz QSKIP, mesmo padrão dos testes de
 * InjetorTexto (memória JIT ID-40). Os getters determinísticos (foundation,
 * formatadores) seguem populados independentemente do keyring.
 */
class TestAppBootstrap : public QObject {
    Q_OBJECT

private:
    // Verdadeiro quando a chave-mestra é resolvível neste ambiente (keyring vivo
    // ou legado presente). Quando falso, o banco não abre e os testes que dele
    // dependem são pulados — não falham.
    static bool keyringDisponivel() {
        return !ChaveMestra::doProcesso().isEmpty();
    }

private slots:
    void initTestCase() {
        // Metadados de organização/app — QStandardPaths/QSettings precisam disso
        // para resolver o diretório de dados onde o banco é criado.
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("AppBootstrapTest");
    }

    /**
     * @brief montar() sobe a infraestrutura e expõe Foundation + repositório.
     *
     * Critério: na estação com keyring, montar() retorna true e os acessores de
     * runtime e de persistência ficam não-nulos. Sem keyring, pula (o banco não
     * pode abrir com segurança — fail-secure).
     */
    void tdd_appBootstrapMontaComSucesso() {
        AppBootstrap bootstrap;
        bool ok = bootstrap.montar();
        if (!keyringDisponivel())
            QSKIP("keyring indisponível neste ambiente — banco não abre (fail-secure)");
        QVERIFY(ok);
        QVERIFY(bootstrap.foundation() != nullptr);
        QVERIFY(bootstrap.repoSessao() != nullptr);
    }

    /**
     * @brief A Foundation é construída sempre (parte determinística da montagem).
     *
     * Independe de keyring/banco: a Foundation, suas portas e engines são montadas
     * antes de qualquer I/O de keystore.
     */
    void tdd_appBootstrapFoundationNaoNulo() {
        AppBootstrap bootstrap;
        bootstrap.montar();
        auto* f = bootstrap.foundation();
        QVERIFY(f != nullptr);
    }

    /**
     * @brief Os 5 formatadores de exportação são registrados (MD, SRT, TXT, JSON, PDF).
     */
    void tdd_appBootstrapFormatadoresPopulados() {
        AppBootstrap bootstrap;
        bootstrap.montar();
        QVERIFY(!bootstrap.formatadores().empty());
        QCOMPARE(static_cast<int>(bootstrap.formatadores().size()), 5);
    }

    /**
     * @brief montar() é idempotente — a segunda chamada é no-op seguro.
     *
     * Protege contra dupla-montagem (ex.: chamada redundante em main + janela).
     * Não recria Foundation nem reabre banco; a infraestrutura permanece válida.
     */
    void tdd_appBootstrapMontarIdempotente() {
        AppBootstrap bootstrap;
        bootstrap.montar();
        IFoundation* primeiro = bootstrap.foundation();
        bootstrap.montar();  // segunda chamada: no-op
        QVERIFY(bootstrap.foundation() != nullptr);
        QCOMPARE(bootstrap.foundation(), primeiro);  // mesma instância — não recriou
    }
};

QTEST_MAIN(TestAppBootstrap)
#include "test_app_bootstrap.moc"
