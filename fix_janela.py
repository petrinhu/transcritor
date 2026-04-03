import re

with open('src/frontend/janela_principal.cpp', 'r') as f:
    content = f.read()

# 1. Corrigir setupConexoes e conexões órfãs
# Vamos reconstruir setupConexoes completamente e remover as órfãs

setup_conexoes_body = """void JanelaPrincipal::setupConexoes() {
    // Conexões de captura
    connect(pimpl_->capturador.get(), &CapturadorAudio::capturaIniciada, this, &JanelaPrincipal::onCapturaIniciada);
    connect(pimpl_->capturador.get(), &CapturadorAudio::capturaParada, this, &JanelaPrincipal::onCapturaParada);
    connect(pimpl_->capturador.get(), &CapturadorAudio::erro, this, &JanelaPrincipal::onCapturaErro);
    connect(pimpl_->capturador.get(), &CapturadorAudio::dispositivoDesconectado, this, &JanelaPrincipal::onDispositivoDesconectado);

    // Conexões de comandos
    connect(pimpl_->comandos.get(), &ProcessadorComandos::pausarSolicitado, this, [this]() {
        if (pimpl_->gravando && !pimpl_->labelStatus->text().contains("Pausado")) {
            pimpl_->capturador->pausar();
            pimpl_->labelStatus->setText("⏸ Pausado (Comando de Voz)");
        }
    });

    connect(pimpl_->comandos.get(), &ProcessadorComandos::continuarSolicitado, this, [this]() {
        if (pimpl_->gravando && pimpl_->labelStatus->text().contains("Pausado")) {
            pimpl_->capturador->retomar();
            pimpl_->labelStatus->setText("🎤 Gravando...");
        }
    });

    connect(pimpl_->comandos.get(), &ProcessadorComandos::apagarUltimaSolicitado, this, [this]() {
        QString texto = pimpl_->editor->toPlainText();
        int lastPonto = texto.lastIndexOf(".");
        if (lastPonto != -1) {
            texto = texto.left(lastPonto + 1);
            pimpl_->editor->setPlainText(texto);
        }
    });

    // Conexão de áudio para waveform
    connect(pimpl_->capturador.get(), &CapturadorAudio::amostrasProntas, this, [this](const std::vector<int16_t>& amostrasInt) {
        pimpl_->waveform->appendAudioData(amostrasInt);
    });
}
"""

# Remover o bloco antigo de setupConexoes e as conexões perdidas
# O padrão é: void JanelaPrincipal::setupConexoes() { ... } até o final das conexões perdidas
start_pattern = r"void JanelaPrincipal::setupConexoes\(\) \{"
end_pattern = r"\}\s+void JanelaPrincipal::keyPressEvent"

# Como a estrutura está muito quebrada, vamos tentar localizar por partes
parts = re.split(start_pattern, content)
if len(parts) > 1:
    pre_setup = parts[0]
    post_setup_parts = re.split(end_pattern, parts[1])
    if len(post_setup_parts) > 1:
        post_setup = "void JanelaPrincipal::keyPressEvent" + post_setup_parts[1]
        new_content = pre_setup + setup_conexoes_body + "\n\n" + post_setup
        with open('src/frontend/janela_principal.cpp', 'w') as f:
            f.write(new_content)
        print("JanelaPrincipal.cpp corrigido com sucesso!")
    else:
        print("Não foi possível encontrar o fim de setupConexoes")
else:
    print("Não foi possível encontrar setupConexoes")
