import re

with open('src/frontend/janela_principal.cpp', 'r') as f:
    content = f.read()

# 1. Definir os slots ausentes
slots_code = """
void JanelaPrincipal::onCapturaIniciada() {
    pimpl_->labelStatus->setText("🎤 Gravando...");
    pimpl_->botaoGravar->setEnabled(false);
    pimpl_->botaoParar->setEnabled(true);
    pimpl_->botaoGravar->setStyleSheet("background-color: #e74c3c; color: white; font-weight: bold; border-radius: 4px;"); // Vermelho para Parar
    pimpl_->botaoParar->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    pimpl_->actGravar->setEnabled(false);
    pimpl_->actParar->setEnabled(true);
}

void JanelaPrincipal::onCapturaParada() {
    pimpl_->labelStatus->setText("⏹ Parado");
    pimpl_->botaoGravar->setEnabled(true);
    pimpl_->botaoParar->setEnabled(false);
    pimpl_->botaoGravar->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold; border-radius: 4px;"); // Verde para Gravar
    pimpl_->botaoParar->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    pimpl_->actGravar->setEnabled(true);
    pimpl_->actParar->setEnabled(false);
}

void JanelaPrincipal::onCapturaErro(const QString& mensagem) {
    pimpl_->labelStatus->setText("❗ Erro: " + mensagem);
    QMessageBox::critical(this, "Erro de Captura", mensagem);
}

void JanelaPrincipal::onDispositivoDesconectado() {
    pimpl_->labelStatus->setText("🔌 Dispositivo desconectado");
    QMessageBox::warning(this, "Dispositivo de Áudio", "O dispositivo de áudio foi desconectado.");
    pararGravacao();
}
"""

# Inserir antes de keyPressEvent
if "void JanelaPrincipal::keyPressEvent" in content:
    content = content.replace("void JanelaPrincipal::keyPressEvent", slots_code + "\nvoid JanelaPrincipal::keyPressEvent")

# 2. Limpar iniciarGravacao e pararGravacao (remover duplicação que deve estar nos slots)
# Vamos simplificar essas funções para apenas chamar o capturador
iniciar_new = """void JanelaPrincipal::iniciarGravacao() {
    if (pimpl_->capturador->iniciar()) {
        pimpl_->gravando = true;
        pimpl_->editorTranscricao->clear();
        pimpl_->bufferAudio.clear();
        pimpl_->timerBackup->start(30000);
    }
}"""

parar_new = """void JanelaPrincipal::pararGravacao() {
    pimpl_->capturador->parar();
    pimpl_->timerBackup->stop();
    pimpl_->gravando = false;
}"""

content = re.sub(r"void JanelaPrincipal::iniciarGravacao\(\) \{.*?\}", iniciar_new, content, flags=re.DOTALL)
content = re.sub(r"void JanelaPrincipal::pararGravacao\(\) \{.*?\}", parar_new, content, flags=re.DOTALL)

with open('src/frontend/janela_principal.cpp', 'w') as f:
    f.write(content)
print("JanelaPrincipal.cpp (v3) corrigido!")
