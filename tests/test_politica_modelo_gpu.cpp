// tests/test_politica_modelo_gpu.cpp
// ID-306: gate de ajuste GPU pré-gravação (requisito do líder: perguntar ANTES
// de gravar). Cobre (a) a POLÍTICA pura (AjusteModelo → ação de UI), (b) o
// DIÁLOGO standalone (microcopy + captura da escolha) e (c) a regra de
// recomendação (large-v3 não cabe em 4 GB → backend marca PrecisaCpu).
#include "backend/motor_whisper.hpp"
#include "frontend/dialogo_modelo_gpu.hpp"
#include "frontend/politica_modelo_gpu.hpp"
#include <QPushButton>
#include <QtTest/QtTest>

using Ajuste = MotorWhisper::AjusteModelo;
using Acao = PoliticaModeloGpu::Acao;

class TestPoliticaModeloGpu : public QObject {
    Q_OBJECT

private slots:
    // ── PoliticaModeloGpu (pura) ──────────────────────────────────────────────

    // GpuOk → grava sem diálogo.
    void tdd_gpuOkGravaDireto() {
        QCOMPARE(PoliticaModeloGpu::decidir(Ajuste::GpuOk), Acao::GravarDireto);
    }

    // PrecisaCpu → pergunta (modelo cabe mas overhead estouraria).
    void tdd_precisaCpuPergunta() {
        QCOMPARE(PoliticaModeloGpu::decidir(Ajuste::PrecisaCpu), Acao::PerguntarAoUsuario);
    }

    // NaoCabe → pergunta (nem o modelo sozinho cabe / sem GPU).
    void tdd_naoCabePergunta() {
        QCOMPARE(PoliticaModeloGpu::decidir(Ajuste::NaoCabe), Acao::PerguntarAoUsuario);
    }

    // ── Recomendação (ID-135): regra canônica avaliarModeloNaGpu ──────────────

    // ID-318 — correção do bug do líder: large-v3 (~3094 MB) CABE numa GPU de 4 GB
    // TOTAL (flash_attn, need ≈ 3622). O backend devolve GpuOk → o Wizard marca
    // [GPU ✅] e o gate pré-gravação grava direto. (Antes, a calibração pré-flash_attn
    // reprovava com PrecisaCpu um modelo que de fato carrega na placa.)
    void tdd_large_v3_cabe_em_4gb_total() {
        const int vram4gb = 4096;
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(3094, vram4gb), Ajuste::GpuOk);
        // E a política, a partir desse veredito, grava sem perguntar.
        QCOMPARE(PoliticaModeloGpu::decidir(MotorWhisper::avaliarModeloNaGpu(3094, vram4gb)),
                 Acao::GravarDireto);
    }

    void tdd_small_e_medium_cabem_em_4gb() {
        const int vram4gb = 4096;
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(466, vram4gb), Ajuste::GpuOk);  // small
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(1528, vram4gb), Ajuste::GpuOk); // medium
    }

    // ── DialogoModeloGpu (standalone, offscreen) ──────────────────────────────

    // Microcopy: cita o nome do modelo, o tamanho em GB e a VRAM em GB.
    void tdd_mensagemCitaModeloTamanhoEVram() {
        const QString msg = DialogoModeloGpu::mensagem("large-v3", 3094, 4096, Ajuste::PrecisaCpu);
        QVERIFY(msg.contains("large-v3"));
        QVERIFY(msg.contains("3.0 GB")); // 3094/1024 ≈ 3.0
        QVERIFY(msg.contains("4.0 GB")); // 4096/1024 = 4.0
    }

    // Sem GPU (vram 0) + NaoCabe: a copy não inventa "0.0 GB de VRAM".
    void tdd_mensagemSemGpuNaoCitaVram() {
        const QString msg = DialogoModeloGpu::mensagem("medium", 1528, 0, Ajuste::NaoCabe);
        QVERIFY(msg.contains("medium"));
        QVERIFY(msg.contains("GPU"));
        QVERIFY(!msg.contains("de VRAM")); // ramo sem-GPU usa frase diferente
    }

    // Escolha default antes de interagir = Cancelar (fechar por Esc não grava).
    void tdd_escolhaDefaultCancelar() {
        DialogoModeloGpu d("large-v3", 3094, 4096, Ajuste::PrecisaCpu);
        QCOMPARE(d.escolha(), DialogoModeloGpu::Escolha::Cancelar);
    }

    // Clicar "Usar na CPU" registra UsarCpu e aceita o diálogo.
    void tdd_clicarCpuRegistraEscolha() {
        DialogoModeloGpu d("large-v3", 3094, 4096, Ajuste::PrecisaCpu);
        auto* btn = d.findChild<QPushButton*>("botaoUsarCpu");
        QVERIFY2(btn != nullptr, "botaoUsarCpu deve existir");
        btn->click();
        QCOMPARE(d.escolha(), DialogoModeloGpu::Escolha::UsarCpu);
    }

    // Clicar "Trocar por modelo menor" registra TrocarModelo.
    void tdd_clicarTrocarRegistraEscolha() {
        DialogoModeloGpu d("large-v3", 3094, 4096, Ajuste::PrecisaCpu);
        auto* btn = d.findChild<QPushButton*>("botaoTrocarModelo");
        QVERIFY2(btn != nullptr, "botaoTrocarModelo deve existir");
        btn->click();
        QCOMPARE(d.escolha(), DialogoModeloGpu::Escolha::TrocarModelo);
    }

    // Clicar "Cancelar" registra Cancelar e rejeita.
    void tdd_clicarCancelarRegistraEscolha() {
        DialogoModeloGpu d("large-v3", 3094, 4096, Ajuste::PrecisaCpu);
        auto* btn = d.findChild<QPushButton*>("botaoCancelar");
        QVERIFY2(btn != nullptr, "botaoCancelar deve existir");
        btn->click();
        QCOMPARE(d.escolha(), DialogoModeloGpu::Escolha::Cancelar);
    }
};

QTEST_MAIN(TestPoliticaModeloGpu)
#include "test_politica_modelo_gpu.moc"
