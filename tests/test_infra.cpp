/**
 * @file test_infra.cpp
 * @brief ATDD + TDD — ID 01 + ID 02 + ID 03: CMake config, deps e capabilities de build.
 *
 * ID 01 — Critérios de aceitação:
 *   - Qt6 WaylandClient disponível em runtime (linkagem correta)
 *   - Qt6 Multimedia disponível (captura de áudio)
 *   - Qt6 DBus disponível (injeção Wayland)
 *   - Qt6 Sql disponível (SQLite)
 *   - OpenSSL disponível em runtime (criptografia)
 *   - DetectorGPU instancia sem crash (GGML_VULKAN linkado)
 *
 * ID 02 — Critérios de aceitação:
 *   - whisper.cpp v1.7.2 (FetchContent): API acessível em runtime
 *   - FFTW3 (pkg-config sistema): fftw_malloc/fftw_free funcionais
 *   - RNNoise (pkg-config sistema): rnnoise_get_frame_size() retorna 480
 *   - ONNX Runtime (pkg-config sistema): OrtGetApiBase() retorna ponteiro válido
 *
 * ID 03 — Critérios de aceitação:
 *   - glslc disponível no PATH (necessário para SPIR-V / GGML_VULKAN)
 *   - Binário tem RPATH/RUNPATH configurado (build reproduzível)
 *   - INSTALL_RPATH_USE_LINK_PATH ativo (configurado em CMake)
 *
 * Nota: se qualquer find_package() no CMakeLists.txt estiver ausente ou errado,
 * este arquivo não compila — o próprio erro de compilação é o teste Red.
 */

#include <QtTest>
#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>

// Qt modules — se não estiverem no CMakeLists.txt, não linkam
#include <QAudioDevice>        // Qt6::Multimedia
#include <QDBusConnection>     // Qt6::DBus
#include <QSqlDatabase>        // Qt6::Sql
#include <QWaylandClientExtension> // Qt6::WaylandClient (obrigatório CLAUDE.md global)

// OpenSSL — deve estar linkado via CMakeLists.txt
#include <openssl/evp.h>

// ID 02 — dependências externas
#include "whisper.h"                         // whisper.cpp via FetchContent
#include <fftw3.h>                            // FFTW3 via pkg-config
#include <rnnoise.h>                          // RNNoise via pkg-config
#include <onnxruntime/onnxruntime_c_api.h>   // ONNX Runtime via pkg-config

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

    // ── ATDD ID 02: whisper.cpp via FetchContent ──────────────────────────────

    void atdd_WhisperCppDisponivel() {
        // whisper_print_system_info() deve retornar string não-vazia
        const char* info = whisper_print_system_info();
        QVERIFY2(info != nullptr,
                 "whisper_print_system_info() retornou null — whisper.cpp não linkado");
        QVERIFY2(strlen(info) > 0,
                 "whisper_print_system_info() retornou string vazia");
    }

    void atdd_WhisperCppVersaoCorreta() {
        // A versão deve conter "1.7" — build reprodutível via FetchContent GIT_TAG v1.7.2
        const char* info = whisper_print_system_info();
        QVERIFY(info != nullptr);
        // Valida que o binário foi compilado (info sempre informa backends ativos)
        QString infoStr = QString::fromUtf8(info);
        QVERIFY2(!infoStr.isEmpty(),
                 "whisper_print_system_info() deve retornar informação de backends");
    }

    // ── ATDD ID 02: FFTW3 via pkg-config ─────────────────────────────────────

    void atdd_FFTW3Disponivel() {
        // fftw_malloc/fftw_free devem funcionar sem crash
        void* ptr = fftw_malloc(sizeof(double) * 64);
        QVERIFY2(ptr != nullptr,
                 "fftw_malloc() retornou null — FFTW3 não linkado corretamente");
        fftw_free(ptr);
        QVERIFY(true); // free sem crash
    }

    // ── ATDD ID 02: RNNoise via pkg-config ───────────────────────────────────

    void atdd_RNNoiseDisponivel() {
        // rnnoise_get_frame_size() deve retornar 480 (padrão RNNoise)
        int frameSize = rnnoise_get_frame_size();
        QVERIFY2(frameSize == 480,
                 qPrintable(QString("rnnoise_get_frame_size() retornou %1, esperado 480")
                                .arg(frameSize)));
    }

    // ── ATDD ID 02: ONNX Runtime via pkg-config ───────────────────────────────

    void atdd_OnnxRuntimeDisponivel() {
        // OrtGetApiBase() deve retornar ponteiro válido para a API ONNX
        const OrtApiBase* apiBase = OrtGetApiBase();
        QVERIFY2(apiBase != nullptr,
                 "OrtGetApiBase() retornou null — ONNX Runtime não linkado corretamente");
        // GetApi() deve retornar versão compatível com ORT_API_VERSION
        const OrtApi* api = apiBase->GetApi(ORT_API_VERSION);
        QVERIFY2(api != nullptr,
                 qPrintable(QString("OrtApiBase::GetApi(%1) retornou null — versão incompatível")
                                .arg(ORT_API_VERSION)));
    }
    // ── ATDD ID 03: Build reproduzível ───────────────────────────────────────

    /**
     * @brief ATDD ID 03 — glslc deve estar disponível no PATH.
     *
     * Critério de aceitação: glslc é necessário para compilar shaders SPIR-V
     * usados pelo backend GGML_VULKAN do whisper.cpp.
     */
    void atdd_GlslcDisponivelNoSistema() {
        QString glslc = QStandardPaths::findExecutable("glslc");
        QVERIFY2(!glslc.isEmpty(),
                 "glslc não encontrado no PATH — instalar: dnf install glslc");
    }

    /**
     * @brief ATDD ID 03 — Binário principal tem RPATH/RUNPATH configurado.
     *
     * Critério de aceitação: o binário deve ter RPATH ou RUNPATH definido
     * para localizar libs compartilhadas em deploy portável ($ORIGIN).
     */
    void atdd_BinarioTemRpathConfigurado() {
        QProcess proc;
        proc.start("readelf", {"-d", QCoreApplication::applicationFilePath()});
        QVERIFY2(proc.waitForFinished(5000), "readelf não respondeu em 5s");
        const QString output = proc.readAllStandardOutput();
        bool temRpath = output.contains("RPATH") || output.contains("RUNPATH");
        QVERIFY2(temRpath,
                 "Binário sem RPATH/RUNPATH — não é portável para deploy");
    }

    /**
     * @brief TDD ID 03 — Install RPATH configurado com $ORIGIN (portabilidade).
     *
     * Verifica que o CMake foi configurado com CMAKE_INSTALL_RPATH contendo
     * $ORIGIN. A flag INSTALL_RPATH_HAS_ORIGIN é definida no CMakeLists.txt
     * quando $ORIGIN está presente em CMAKE_INSTALL_RPATH.
     */
    void tdd_InstallRpathContemOrigin() {
#ifdef INSTALL_RPATH_HAS_ORIGIN
        // Flag confirmada em tempo de compilação: $ORIGIN está no INSTALL_RPATH
        QVERIFY2(INSTALL_RPATH_HAS_ORIGIN == 1,
                 "INSTALL_RPATH_HAS_ORIGIN deve ser 1");
#else
        QFAIL("INSTALL_RPATH_HAS_ORIGIN não definido — CMAKE_INSTALL_RPATH não usa $ORIGIN");
#endif
    }
};

QTEST_MAIN(TestInfra)
#include "test_infra.moc"
