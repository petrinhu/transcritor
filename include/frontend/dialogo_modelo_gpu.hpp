#pragma once

#include "backend/motor_whisper.hpp"
#include <QDialog>
#include <QString>

class QPushButton;

/**
 * @class DialogoModeloGpu
 * @brief Diálogo modal bloqueante pré-gravação: "o modelo não cabe na GPU" (ID-306).
 *
 * Camada: Frontend. Standalone QDialog (mesmo padrão de DialogoRevisaoFalantes /
 * DoctorLock) — instanciável e dirigível sob QT_QPA_PLATFORM=offscreen, logo
 * headless-testável.
 *
 * Requisito do líder (2026-06-14): a pergunta e as opções são apresentadas ANTES
 * de iniciar a gravação, quando MotorWhisper::avaliarModeloNaGpu devolve
 * PrecisaCpu ou NaoCabe. Mostra o nome do modelo, o tamanho (~X GB) e a VRAM
 * disponível (~Y GB) e oferece três escolhas mutuamente exclusivas:
 *
 *   - UsarCpu       (objectName "botaoUsarCpu")     → grava na CPU (mais lento).
 *   - TrocarModelo  (objectName "botaoTrocarModelo")→ abre o seletor de modelos;
 *                                                      NÃO grava ainda.
 *   - Cancelar      (objectName "botaoCancelar")    → não grava.
 *
 * O diálogo é "burro": só captura a escolha do médico. A janela é quem aciona
 * forcarCpu / abre Configurações / inicia (ou não) a captura conforme escolha().
 */
class DialogoModeloGpu : public QDialog {
    Q_OBJECT

public:
    /// Escolha do médico (default Cancelar — fecho por Esc/título = não gravar).
    enum class Escolha { Cancelar, UsarCpu, TrocarModelo, UsarGpuMesmoAssim };

    /**
     * @param nomeModelo  Nome do modelo selecionado (ex.: "large-v3").
     * @param modeloMb    Tamanho do modelo em MB (para "~X GB" na microcopy).
     * @param vramMb      VRAM disponível em MB (para "~Y GB"; 0 = sem GPU).
     * @param ajuste      Veredito do backend (PrecisaCpu vs NaoCabe muda a copy).
     * @param parent      Janela-mãe.
     */
    explicit DialogoModeloGpu(const QString& nomeModelo, int modeloMb, int vramMb,
                              MotorWhisper::AjusteModelo ajuste, QWidget* parent = nullptr);

    /// Escolha feita pelo médico (válida após exec()).
    [[nodiscard]] Escolha escolha() const { return escolha_; }

    /**
     * @brief Microcopy do corpo do diálogo — pura e testável sem instanciar o widget.
     *
     * Ex.: "O modelo large-v3 (~2.9 GB) não cabe na sua GPU (4.0 GB de VRAM)."
     */
    [[nodiscard]] static QString mensagem(const QString& nomeModelo, int modeloMb, int vramMb,
                                          MotorWhisper::AjusteModelo ajuste);

private:
    Escolha escolha_ = Escolha::Cancelar;
};
