#pragma once

#include "backend/motor_whisper.hpp"

/**
 * @class PoliticaModeloGpu
 * @brief Lógica pura da decisão pré-gravação "este modelo cabe na GPU?" (ID-306).
 *
 * Camada: Frontend (lógica de UI desacoplada do widget — headless-testável).
 *
 * Requisito do líder (2026-06-14, não-negociável): o médico tem que ser avisado e
 * escolher ANTES de iniciar a gravação se o modelo selecionado NÃO cabe na VRAM —
 * e não descobrir só DURANTE a gravação (quando o estouro de VRAM já matou a
 * transcrição). Esta classe traduz o veredito técnico do backend
 * (MotorWhisper::avaliarModeloNaGpu, ID-305) na AÇÃO que a UI deve tomar.
 *
 * NÃO consulta hardware nem QSettings: recebe o `AjusteModelo` já avaliado pela
 * janela (que compõe modelo_mb + vram_mb). Função estática pura — sem estado, sem
 * QObject. O diálogo (DialogoModeloGpu) e a janela apenas consomem este predicado.
 */
class PoliticaModeloGpu {
public:
    /**
     * @brief O que a UI deve fazer ANTES de gravar, dado o veredito do backend.
     *  - GravarDireto : modelo cabe na GPU (GpuOk) → inicia a captura sem diálogo.
     *  - PerguntarAoUsuario : modelo NÃO cabe (PrecisaCpu/NaoCabe) → diálogo
     *    bloqueante com as 3 escolhas (CPU / trocar modelo / cancelar).
     */
    enum class Acao { GravarDireto, PerguntarAoUsuario };

    /**
     * @brief Mapeia o veredito técnico (AjusteModelo) na ação de UI.
     *
     * @param ajuste Resultado de MotorWhisper::avaliarModeloNaGpu(modelo_mb, vram_mb).
     * @return GravarDireto se GpuOk; PerguntarAoUsuario caso contrário.
     */
    [[nodiscard]] static Acao decidir(MotorWhisper::AjusteModelo ajuste);
};
