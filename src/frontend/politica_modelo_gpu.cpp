#include "frontend/politica_modelo_gpu.hpp"

PoliticaModeloGpu::Acao PoliticaModeloGpu::decidir(MotorWhisper::AjusteModelo ajuste) {
    // GpuOk é o único veredito que dispensa interação: o modelo + overhead de
    // inferência cabem na VRAM, então grava direto. PrecisaCpu (modelo cabe mas o
    // overhead estouraria) e NaoCabe (nem o modelo sozinho cabe) levam ambos ao
    // mesmo caminho de UI — perguntar antes de gravar; o diálogo diferencia a
    // microcopy pelo AjusteModelo, mas a AÇÃO é a mesma.
    switch (ajuste) {
    case MotorWhisper::AjusteModelo::GpuOk:
        return Acao::GravarDireto;
    case MotorWhisper::AjusteModelo::PrecisaCpu:
    case MotorWhisper::AjusteModelo::NaoCabe:
        return Acao::PerguntarAoUsuario;
    }
    return Acao::PerguntarAoUsuario; // fail-safe: veredito desconhecido → pergunta
}
