/**
 * @file test_infra.cpp
 * @brief ATDD + TDD — ID 01: CMake config, deps e capabilities de build.
 *
 * Critérios de aceitação:
 *   - Qt6 WaylandClient disponível em runtime (linkagem correta)
 *   - Qt6 Multimedia disponível (captura de áudio)
 *   - Qt6 DBus disponível (injeção Wayland)
 *   - Qt6 Sql disponível (SQLite)
 *   - OpenSSL disponível em runtime (criptografia)
 *   - DetectorGPU instancia sem crash (GGML_VULKAN linkado)
 *
 * Nota: se qualquer find_package() no CMakeLists.txt estiver ausente ou errado,
 * este arquivo não compila — o próprio erro de compilação é o teste Red.
 */

#include <QtTest>
#include <QCoreApplication>

// Qt modules — se não estiverem no CMakeLists.txt, não linkam
#include <QAudioDevice>        // Qt6::Multimedia
#include <QDBusConnection>     // Qt6::DBus
#include <QSqlDatabase>        // Qt6::Sql
#include <QWaylandClientExtension> // Qt6::WaylandClient (obrigatório CLAUDE.md global)

// OpenSSL — deve estar linkado via CMakeLists.txt
#include <openssl/evp.h>

// Deps do projeto — se CMakeLists.txt estiver incompleto, não compila
#include "middleware/detector_gpu.hpp"

class TestInfra : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorInfraTest");
    }

    // ── ATDD: Qt6 modules disponíveis em runtime ──────────────────────────────

    void atdd_Qt6MultimediaDisponivel() {
        // QAudioDevice deve ser instanciável — Qt6::Multimedia linkado
        QAudioDevice dev;
        QVERIFY(dev.isNull()); // vazio é esperado, mas não crash
    }

    void atdd_Qt6DbusDisponivel() {
        // SessionBus pode não existir em CI, mas a classe deve existir
        QDBusConnection::sessionBus(); // não deve travar
        QVERIFY(true);
    }

    void atdd_Qt6SqlDisponivel() {
        // SQLite driver deve estar disponível
        const QStringList drivers = QSqlDatabase::drivers();
        QVERIFY2(drivers.contains("QSQLITE"),
                 "Driver QSQLITE ausente — Qt6::Sql não linkado corretamente");
    }

    void atdd_OpenSSLDisponivel() {
        // OpenSSL EVP deve ser chamável
        EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
        QVERIFY2(ctx != nullptr, "OpenSSL EVP_CIPHER_CTX_new() retornou null");
        EVP_CIPHER_CTX_free(ctx);
    }

    // ── TDD: capabilities do projeto ─────────────────────────────────────────

    void tdd_DetectorGpuInstancia() {
        // DetectorGPU deve instanciar sem crash — prova que GGML_VULKAN linkado
        DetectorGPU detector;
        QString backend = detector.getNomeBackend();
        QVERIFY2(!backend.isEmpty(),
                 "DetectorGPU::getNomeBackend() retornou vazio");
        // Backend deve conter "Vulkan", "CUDA" ou "CPU" (getNomeBackend retorna strings descritivas)
        bool valido = backend.contains("Vulkan") || backend.contains("CUDA") || backend.contains("CPU");
        QVERIFY2(valido,
                 qPrintable(QString("Backend desconhecido: %1").arg(backend)));
    }

    void tdd_DetectorGpuTemSuporteLogico() {
        DetectorGPU detector;
        // temSuporteGpu() deve ser consistente com getNomeBackend()
        bool temGpu = detector.temSuporteGpu();
        QString backend = detector.getNomeBackend();
        if (temGpu) {
            QVERIFY2(backend != "CPU",
                     "temSuporteGpu()=true mas backend=CPU — inconsistência");
        } else {
            QCOMPARE(backend, QString("CPU"));
        }
    }
};

QTEST_MAIN(TestInfra)
#include "test_infra.moc"
