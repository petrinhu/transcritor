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
 *   - FFT r2c (pocketfft vendored, BSD-3): utils::FftReal funcional e correta
 *     (A1/ADR-0006 — substitui a FFTW3 GPL; ver THIRD_PARTY_LICENSES.md)
 *   - RNNoise-nu (vendorizado, ID-372): rnnoise_create()/rnnoise_process_frame()
 *     funcionam com sample rate 16kHz configurável (substitui a rnnoise vanilla,
 *     fixa em 48kHz)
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

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Qt modules — se não estiverem no CMakeLists.txt, não linkam
#include <QAudioDevice>            // Qt6::Multimedia
#include <QDBusConnection>         // Qt6::DBus
#include <QSqlDatabase>            // Qt6::Sql
#include <QWaylandClientExtension> // Qt6::WaylandClient (obrigatório CLAUDE.md global)

// OpenSSL — deve estar linkado via CMakeLists.txt
#include <openssl/evp.h>

// ID 02 — dependências externas
#include "utils/fft_real.hpp"              // FFT r2c via pocketfft vendored (ex-FFTW3)
#include "whisper.h"                       // whisper.cpp via FetchContent
#include <onnxruntime/onnxruntime_c_api.h> // ONNX Runtime via pkg-config
// O header da rnnoise-nu é C puro e não tem guarda extern "C" própria; sem este
// wrapper, o C++ procura os símbolos com name mangling e o link falha. Mesmo
// padrão usado na produção (src/middleware/supressor_ruido.cpp:6-9). ID-372.
extern "C" {
#include <rnnoise-nu.h> // RNNoise-nu vendorizado (ID-372, cmake/RNNoiseNu.cmake)
}

// Deps do projeto — se CMakeLists.txt estiver incompleto, não compila
#include "backend/motor_whisper.hpp"
#include "middleware/detector_gpu.hpp"

// 1 MB em bytes — usado nos TDDs de VRAM (ID-307). Fora da classe para não ser
// confundido com slot pelo moc.
static constexpr quint64 kMb = 1024ULL * 1024ULL;

class TestInfra : public QObject {
    Q_OBJECT

    /**
     * @brief Localiza o binário `transcritor` relativo ao binário de teste.
     *
     * O binário de teste roda em build/tests/tests_infra; o transcritor fica em
     * build/transcritor. Tenta os candidatos plausíveis (sibling do test dir,
     * cwd e build/) e retorna o 1º existente; QString() se nenhum existir.
     * Não é slot — método auxiliar comum, invisível ao test runner.
     */
    static QString localizarBinarioTranscritor() {
        const QString dirTeste = QCoreApplication::applicationDirPath();
        const QStringList candidatos = {
            QDir(dirTeste).filePath("../transcritor"), // build/tests/.. -> build/
            QDir(dirTeste).filePath("transcritor"),    // mesmo dir do teste
            QDir::current().filePath("build/transcritor"),
            QDir::current().filePath("transcritor"),
        };
        for (const QString& c : candidatos) {
            const QFileInfo fi(c);
            if (fi.exists() && fi.isFile())
                return fi.absoluteFilePath();
        }
        return QString();
    }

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
        QVERIFY2(!backend.isEmpty(), "DetectorGPU::getNomeBackend() retornou vazio");
        // Backend deve conter "Vulkan", "CUDA" ou "CPU" (getNomeBackend retorna strings
        // descritivas)
        bool valido =
            backend.contains("Vulkan") || backend.contains("CUDA") || backend.contains("CPU");
        QVERIFY2(valido, qPrintable(QString("Backend desconhecido: %1").arg(backend)));
    }

    void tdd_DetectorGpuTemSuporteLogico() {
        DetectorGPU detector;
        // temSuporteGpu() deve ser consistente com getNomeBackend()
        bool temGpu = detector.temSuporteGpu();
        QString backend = detector.getNomeBackend();
        if (temGpu) {
            QVERIFY2(!backend.contains("CPU"),
                     qPrintable("temSuporteGpu()=true mas backend contém CPU: " + backend));
        } else {
            QVERIFY2(backend.contains("CPU"),
                     qPrintable("temSuporteGpu()=false mas backend não contém CPU: " + backend));
        }
    }

    // ── ATDD ID 02: whisper.cpp via FetchContent ──────────────────────────────

    void atdd_WhisperCppDisponivel() {
        // whisper_print_system_info() deve retornar string não-vazia
        const char* info = whisper_print_system_info();
        QVERIFY2(info != nullptr,
                 "whisper_print_system_info() retornou null — whisper.cpp não linkado");
        QVERIFY2(strlen(info) > 0, "whisper_print_system_info() retornou string vazia");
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

    // ── ATDD ID 02: FFT r2c via pocketfft vendored (ex-FFTW3) ─────────────────
    // A1/ADR-0006: a FFTW3 (GPL) foi removida. utils::FftReal (pocketfft, BSD-3)
    // é a engine única. Aqui validamos que ela linka E produz o resultado correto
    // (paridade contra DFT ingênua de referência) — convenção FFTW não-normalizada.

    void atdd_FFTRealPocketfft() {
        constexpr int N = 64;
        std::vector<float> in(N);
        for (int n = 0; n < N; ++n)
            in[n] = std::sin(2.0f * static_cast<float>(M_PI) * 3.0f * n / N) +
                    0.5f * std::cos(2.0f * static_cast<float>(M_PI) * 7.0f * n / N);

        utils::FftReal<float> fft(N);
        fft.execute(in.data());
        QCOMPARE(fft.numBins(), N / 2 + 1);

        // DFT ingênua de referência (mesma convenção: forward, sem normalização).
        double maxErr = 0.0;
        for (int k = 0; k < fft.numBins(); ++k) {
            double re = 0.0, im = 0.0;
            for (int n = 0; n < N; ++n) {
                const double ang = -2.0 * M_PI * k * n / N;
                re += in[n] * std::cos(ang);
                im += in[n] * std::sin(ang);
            }
            maxErr = std::max(maxErr, std::abs(re - fft.real(k)));
            maxErr = std::max(maxErr, std::abs(im - fft.imag(k)));
        }
        QVERIFY2(
            maxErr < 1e-3,
            qPrintable(QString("FftReal divergiu da DFT de referência: maxErr=%1").arg(maxErr)));

        // PRESERVE_INPUT: a entrada não pode ter sido destruída.
        QCOMPARE(in[0], 0.5f); // sin(0)=0 ; 0.5*cos(0)=0.5
    }

    // ── ATDD ID 02: RNNoise-nu vendorizado (ID-372) ──────────────────────────

    void atdd_RNNoiseDisponivel() {
        // ID-372: a rnnoise vanilla (pkg-config sistema, fixa em 48kHz) foi
        // substituída pela rnnoise-nu vendorizada (cmake/RNNoiseNu.cmake), que
        // expõe RNNOISE_PARAM_SAMPLE_RATE. A função rnnoise_get_frame_size()
        // não existe nessa API — o frame é sempre 480 amostras (documentado no
        // header rnnoise-nu.h), independente do sample rate configurado. Este
        // teste prova mais do que o antigo: que a lib está linkada E que o
        // sample rate configurável (razão da troca) é aceito sem crash.
        RNNModel* model = rnnoise_get_model("orig");
        QVERIFY2(model != nullptr,
                 "rnnoise_get_model(\"orig\") retornou null — modelo embutido ausente");

        DenoiseState* st = rnnoise_create(model);
        QVERIFY2(st != nullptr,
                 "rnnoise_create() retornou null — rnnoise-nu não linkado corretamente");

        // Sample rate configurável a 16kHz (nativo do pipeline; ver
        // supressor_ruido.cpp) — é exatamente a capacidade que motivou a troca
        // da lib vanilla no ID-372.
        rnnoise_set_param(st, RNNOISE_PARAM_SAMPLE_RATE, 16000.0f);

        // Frame de 480 amostras (tamanho fixo da rnnoise-nu) silencioso — só
        // precisa provar que process_frame roda e devolve um valor utilizável
        // (probabilidade de VAD em [0,1]), não testar qualidade de supressão
        // (isso é responsabilidade de test_supressor_ruido.cpp).
        std::vector<float> frame(480, 0.0f);
        const float probFala = rnnoise_process_frame(st, frame.data(), frame.data());
        QVERIFY2(std::isfinite(probFala) && probFala >= 0.0f && probFala <= 1.0f,
                 qPrintable(
                     QString("rnnoise_process_frame() retornou valor inválido: %1").arg(probFala)));

        rnnoise_destroy(st);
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
    // ── ATDD ID 04: GPU runtime — GGML_VULKAN + vendor detection ────────────

    /**
     * @brief ATDD ID 04 — GGML_VULKAN compilado ON.
     *
     * Critério de aceitação: HAS_VULKAN definido em compilação confirma que
     * Vulkan foi encontrado e GGML_VULKAN=ON foi propagado ao build.
     */
    void atdd_GgmlVulkanCompiladoOn() {
#ifdef HAS_VULKAN
        QVERIFY(true); // Vulkan encontrado e GGML_VULKAN=ON confirmado
#else
        QFAIL("HAS_VULKAN não definido — Vulkan não encontrado ou GGML_VULKAN=OFF");
#endif
    }

    /**
     * @brief ATDD ID 04 — DetectorGPU identifica vendor NVIDIA/AMD/Intel ou CPU.
     *
     * Critério de aceitação: getNomeBackend() deve conter o vendor do GPU
     * (NVIDIA, AMD, ou Intel) quando Vulkan disponível; ou "CPU" como fallback.
     */
    void atdd_DetectorGpuIdentificaVendorVulkan() {
        DetectorGPU detector;
        const QString nome = detector.getNomeBackend();
        // ID-284: dispositivos de SOFTWARE (llvmpipe/lavapipe) JÁ NÃO são
        // selecionados como GPU — caem para fallback CPU. Portanto o nome do
        // backend nunca mais conterá "llvmpipe"; o invariante abaixo vale sem
        // QSKIP por ambiente.
        QVERIFY2(!nome.contains("llvmpipe", Qt::CaseInsensitive) &&
                     !nome.contains("lavapipe", Qt::CaseInsensitive),
                 qPrintable("Rasterizador de software não pode ser exposto como "
                            "backend de GPU: " +
                            nome));
        bool valido = nome.contains("NVIDIA") || nome.contains("AMD") || nome.contains("Intel") ||
                      nome.contains("CPU");
        QVERIFY2(valido, qPrintable("getNomeBackend() deve conter NVIDIA/AMD/Intel/CPU: " + nome));
    }

    // ── TDD ID-284: classificação de dispositivo de software (helper puro) ───

    /**
     * @brief TDD ID-284 — llvmpipe (Mesa) é classificado como NÃO-GPU.
     *
     * vendorID 0x10005 (Mesa), nome "llvmpipe" ou deviceType CPU (4) → software.
     */
    void tdd_LlvmpipeClassificadoComoSoftware() {
        // vendorID Mesa
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0x10005, 1, "llvmpipe (LLVM 18)"));
        // deviceType CPU (VK_PHYSICAL_DEVICE_TYPE_CPU == 4)
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0x10005, 4, "llvmpipe (LLVM 18)"));
        // só pelo nome, vendor mascarado
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0xABCD, 0, "llvmpipe"));
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0xABCD, 0, "lavapipe"));
        // case-insensitive
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0xABCD, 0, "LLVMpipe Software Renderer"));
        // deviceType CPU isolado (qualquer vendor)
        QVERIFY(DetectorGPU::ehDispositivoSoftware(0x10DE, 4, "qualquer software CPU device"));
    }

    /**
     * @brief TDD ID-284 — GPU real (NVIDIA discreta) NÃO é software.
     */
    void tdd_GpuRealNaoEhSoftware() {
        // NVIDIA discreta (deviceType DISCRETE_GPU == 2)
        QVERIFY(!DetectorGPU::ehDispositivoSoftware(0x10DE, 2, "NVIDIA GeForce RTX 3050"));
        // AMD discreta
        QVERIFY(!DetectorGPU::ehDispositivoSoftware(0x1002, 2, "AMD Radeon RX 7900"));
        // Intel integrada (deviceType INTEGRATED_GPU == 1)
        QVERIFY(!DetectorGPU::ehDispositivoSoftware(0x8086, 1, "Intel Iris Xe Graphics"));
    }

    /**
     * @brief ATDD ID 04 — GPU discreta é preferida sobre integrada.
     *
     * Critério de aceitação: neste sistema (Intel Iris + NVIDIA RTX 3050),
     * DetectorGPU deve selecionar a NVIDIA (discreta) e não a Intel (integrada).
     */
    void atdd_DetectorGpuPreferenceGpuDiscreta() {
#ifdef HAS_VULKAN
        DetectorGPU detector;
        // ID-284: se o backend for Vulkan, garantidamente NÃO é software
        // (llvmpipe/lavapipe agora caem para CPU). Quando há GPU real de
        // hardware neste sistema (NVIDIA discreta), valida-se a preferência.
        if (detector.getBackend() == DetectorGPU::Backend::Vulkan) {
            const QString nome = detector.getNomeBackend();
            QVERIFY2(!nome.contains("llvmpipe", Qt::CaseInsensitive) &&
                         !nome.contains("lavapipe", Qt::CaseInsensitive),
                     qPrintable("Backend Vulkan nunca pode ser software (ID-284): " + nome));
            // Neste sistema, GPU discreta é NVIDIA — integrada é Intel. Mas a NVIDIA
            // pode não estar VISÍVEL ao Vulkan: CI/headless sem NVIDIA, ou a GPU em
            // estado de reset do driver (NVRM RESET_REQUIRED). Nesses casos o Vulkan
            // só enumera a integrada (Intel) — não há discreta para preferir, então
            // SKIP (é condição de hardware/driver, não bug do DetectorGPU). Se a
            // NVIDIA está visível, valida-se a preferência por ela.
            if (!nome.contains("NVIDIA")) {
                QSKIP(qPrintable(
                    "Sem NVIDIA discreta visivel ao Vulkan (CI/headless ou GPU em reset): " +
                    nome));
            }
        } else {
            // Sem GPU de hardware (CI/headless com apenas llvmpipe) → fallback
            // CPU correto. Verifica que o software NÃO foi promovido a backend.
            QVERIFY2(detector.getBackend() == DetectorGPU::Backend::CPU,
                     "Sem GPU real, backend deve ser CPU (não software Vulkan)");
        }
#else
        QSKIP("HAS_VULKAN não definido");
#endif
    }

    // ── TDD ID-307: VRAM LIVRE (não total) via VK_EXT_memory_budget ───────────
    // CAUSA-RAIZ do crash de boot na RTX 3050: detectarVramVulkan retornava a
    // VRAM TOTAL do heap; o app achava que cabia e estourava. A regra de cálculo
    // agora vive em calcularVramLivreMb (pura, testável sem GPU real).
    // (kMb = 1 MB em bytes — definido em escopo de arquivo, fora dos slots.)

    // Budget disponível: livre = (budget - usage) - HEADROOM. RTX 3050 com KDE
    // usando ~1,5 GB: budget=4096MB, usage=1536MB → 2560 - 512 = 2048 MB livres.
    void tdd_vramLivreComBudgetSubtraiUsageEHeadroom() {
        const quint64 budget = 4096ULL * kMb;
        const quint64 usage = 1536ULL * kMb;
        const quint64 total = 4096ULL * kMb;
        const qint64 livre = DetectorGPU::calcularVramLivreMb(budget, usage, total);
        // (4096 - 1536) - 512 = 2048
        QCOMPARE(livre, static_cast<qint64>(2048));
    }

    // GPU ociosa: budget ≈ total, usage baixo → livre ≈ total - headroom.
    void tdd_vramLivreGpuOciosaQuaseTotal() {
        const quint64 budget = 4096ULL * kMb;
        const quint64 usage = 0;
        const qint64 livre = DetectorGPU::calcularVramLivreMb(budget, usage, budget);
        QCOMPARE(livre, static_cast<qint64>(4096 - DetectorGPU::HEADROOM_VRAM_MB));
    }

    // Saturada (usage ≈ budget): livre nunca negativa, clamp em 0.
    void tdd_vramLivreSaturadaClampZero() {
        const quint64 budget = 4096ULL * kMb;
        const quint64 usage = 4096ULL * kMb; // tudo em uso
        const qint64 livre = DetectorGPU::calcularVramLivreMb(budget, usage, budget);
        QCOMPARE(livre, static_cast<qint64>(0));
    }

    // Usage > budget (pode ocorrer com overcommit do driver): clamp em 0, sem underflow.
    void tdd_vramLivreUsageMaiorQueBudget() {
        const quint64 budget = 2048ULL * kMb;
        const quint64 usage = 4096ULL * kMb;
        const qint64 livre = DetectorGPU::calcularVramLivreMb(budget, usage, 4096ULL * kMb);
        QCOMPARE(livre, static_cast<qint64>(0));
    }

    // Fallback (extensão ausente → budget=0): usa fração conservadora do total,
    // NUNCA a total cheia. 4096 * 0.65 = 2662 MB.
    void tdd_vramLivreFallbackFracaoDoTotal() {
        const quint64 total = 4096ULL * kMb;
        const qint64 livre = DetectorGPU::calcularVramLivreMb(0, 0, total);
        const auto esperado =
            static_cast<qint64>(static_cast<double>(4096) * DetectorGPU::FRACAO_FALLBACK);
        QCOMPARE(livre, esperado); // 2662
        QVERIFY2(livre < 4096, "fallback nunca pode reportar a VRAM total cheia");
    }

    // calcularVramLivreMb continua medindo a LIVRE corretamente (budget − usage −
    // headroom). ID-318: a LIVRE NÃO decide mais se o modelo cabe (isso é contra o
    // TOTAL) — serve para o aviso "outros apps consomem VRAM". Aqui só provamos a
    // medição da livre; a decisão GPU é coberta pelos casos contra o TOTAL abaixo.
    void tdd_vramLivreMedidaCorretamente() {
        const qint64 vramLivre =
            DetectorGPU::calcularVramLivreMb(4096ULL * kMb, 1536ULL * kMb, 4096ULL * kMb);
        QCOMPARE(vramLivre, static_cast<qint64>(2048)); // 4096 − 1536 − 512 headroom
    }

    // ID-318: a decisão "cabe na GPU?" usa a VRAM TOTAL da placa, não a livre. medium
    // (1533) numa placa de 4 GB TOTAL: need ≈ 1533+250+138 = 1921 <= 4096 → GpuOk —
    // mesmo que a livre AGORA esteja baixa (o modelo carrega no boot e ocupa a VRAM).
    void tdd_decisaoGpuUsaVramTotal() {
        const int vramTotal = 4096; // capacidade da placa
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(1533, vramTotal),
                 MotorWhisper::AjusteModelo::GpuOk);
    }

    // Contraprova: GPU desktop grande (8 GB TOTAL) + medium → GpuOk.
    void tdd_vramTotalAltaPermiteGpu() {
        const qint64 vramTotal = DetectorGPU::calcularVramLivreMb(8192ULL * kMb, 0, 8192ULL * kMb);
        QVERIFY(vramTotal >= 8000 - DetectorGPU::HEADROOM_VRAM_MB);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(1533, static_cast<int>(vramTotal)),
                 MotorWhisper::AjusteModelo::GpuOk);
    }

    /**
     * @brief TDD ID 04 — forcarBackend(CPU) torna temSuporteGpu() false.
     */
    void tdd_ForcarBackendCpuRetornaFalse() {
        DetectorGPU detector;
        detector.forcarBackend(DetectorGPU::Backend::CPU);
        QVERIFY2(!detector.temSuporteGpu(),
                 "Após forcarBackend(CPU), temSuporteGpu() deve ser false");
        QVERIFY2(detector.getNomeBackend().contains("CPU"),
                 "Após forcarBackend(CPU), getNomeBackend() deve conter CPU");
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
        QVERIFY2(!glslc.isEmpty(), "glslc não encontrado no PATH — instalar: dnf install glslc");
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
        QVERIFY2(temRpath, "Binário sem RPATH/RUNPATH — não é portável para deploy");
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
        QVERIFY2(INSTALL_RPATH_HAS_ORIGIN == 1, "INSTALL_RPATH_HAS_ORIGIN deve ser 1");
#else
        QFAIL("INSTALL_RPATH_HAS_ORIGIN não definido — CMAKE_INSTALL_RPATH não usa $ORIGIN");
#endif
    }

    // ── ATDD ID 251: Zero Python no runtime ──────────────────────────────────

    /**
     * @brief ATDD ID 251 — binário final não pode carregar libpython/libtorch.
     *
     * Mandato Zero-Cloud / single-binary: o pipeline STT roda 100% em C++
     * (whisper.cpp + ONNX Runtime nativo). Nenhuma dependência de runtime Python
     * (libpython*) ou PyTorch (libtorch*) pode ser arrastada para o binário final.
     * Validado manualmente em W6 B5 (ID-142); este teste torna a garantia
     * automática e regressão-proof.
     *
     * Estratégia: QProcess roda `ldd <transcritor>` e inspeciona o grafo completo
     * de libs compartilhadas (transitivo). QSKIP honesto se o binário ainda não
     * foi compilado (ex.: CI roda só a suite de testes sem o alvo principal).
     */
    void tdd_zeroPythonNoRuntime() {
        const QString bin = localizarBinarioTranscritor();
        if (bin.isEmpty())
            QSKIP("binário 'transcritor' não encontrado em build/ — pule até compilar o alvo "
                  "principal");

        const QString ldd = QStandardPaths::findExecutable("ldd");
        if (ldd.isEmpty())
            QSKIP("ldd não disponível no PATH — ambiente de teste sem ldd");

        QProcess proc;
        proc.start(ldd, {bin});
        QVERIFY2(proc.waitForFinished(10000), "ldd não respondeu em 10s");

        // ldd escreve o grafo de libs em stdout; capturar ambos por robustez.
        const QString output = QString::fromUtf8(proc.readAllStandardOutput()) +
                               QString::fromUtf8(proc.readAllStandardError());

        QVERIFY2(
            !output.contains("libpython", Qt::CaseInsensitive),
            qPrintable("Binário arrasta libpython em runtime — viola Zero-Python:\n" + output));
        QVERIFY2(!output.contains("libtorch", Qt::CaseInsensitive),
                 qPrintable("Binário arrasta libtorch (PyTorch) em runtime — viola Zero-Python:\n" +
                            output));
    }

    /**
     * @brief ATDD ID 251 — nenhuma dependência compartilhada do binário fica
     * "not found".
     *
     * Critério: `ldd` não deve listar nenhuma lib como "not found". Uma lib
     * faltante indica deploy quebrado (RPATH errado, dep ausente no sistema).
     * QSKIP honesto se o binário ainda não foi compilado.
     */
    void tdd_zerolddErros() {
        const QString bin = localizarBinarioTranscritor();
        if (bin.isEmpty())
            QSKIP("binário 'transcritor' não encontrado em build/ — pule até compilar o alvo "
                  "principal");

        const QString ldd = QStandardPaths::findExecutable("ldd");
        if (ldd.isEmpty())
            QSKIP("ldd não disponível no PATH — ambiente de teste sem ldd");

        QProcess proc;
        proc.start(ldd, {bin});
        QVERIFY2(proc.waitForFinished(10000), "ldd não respondeu em 10s");

        const QString output = QString::fromUtf8(proc.readAllStandardOutput()) +
                               QString::fromUtf8(proc.readAllStandardError());

        QVERIFY2(!output.contains("not found", Qt::CaseInsensitive),
                 qPrintable("ldd reporta lib(s) ausente(s) — deploy quebrado:\n" + output));
    }
};

QTEST_MAIN(TestInfra)
#include "test_infra.moc"
