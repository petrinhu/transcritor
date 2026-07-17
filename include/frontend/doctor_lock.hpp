#pragma once

#include "foundation/erros_sidecar.hpp" // W-M3 T4: ErroSidecar do sinal perfilVozFalhou
#include "foundation/perfil_voz.hpp"    // W-M3 T4: PerfilVoz do sinal perfilVozExtraido
#include <QDialog>
#include <memory>
#include <vector>

class QPushButton;
class QProgressBar;
class QLabel;
class QLineEdit;
class IAudioCaptura;
class IMotorDiarizacao;
class IFoundation;          // ID-189: fonte da verdade sobre sessão ativa (estaAtiva())
class IAnalisadorPosSessao; // W-M3 T4: porta do sidecar (modo "enroll")
class RepositorioPerfilVoz; // W-M3 T4: persiste o perfil extraído (fwd decl — ver ID-157)

/**
 * @class DoctorLock
 * @brief Widget para calibração de voz e bloqueio de identidade do médico.
 *
 * Camada: Frontend
 * Responsabilidade: Capturar amostra de voz do médico para calibrar
 * o VAD e registrar o embedding inicial (DoctorLock).
 */
class DoctorLock : public QDialog {
    Q_OBJECT

public:
    // W-M3 T4: `analisador` NO FIM da lista, com default nullptr — preserva os call
    // sites/mocks existentes (ctor de 1..4 args). nullptr ou !disponivel() mantém o
    // caminho LEGADO (CAM++ síncrono, ID-18); com o sidecar disponível, finalizar()
    // passa a extrair o perfil via modo "enroll" (assíncrono).
    explicit DoctorLock(IMotorDiarizacao* motorDiarizacao, IAudioCaptura* capturador = nullptr,
                        IFoundation* foundation = nullptr, QWidget* parent = nullptr,
                        IAnalisadorPosSessao* analisador = nullptr);
    ~DoctorLock() override;

    // W-M3 T4: fechar o diálogo (Cancelar/Esc/X) durante o processamento assíncrono
    // não cancela o subprocesso do sidecar — só marca o resultado tardio para ser
    // ignorado (ver processando_). Mantido PÚBLICO — mesma visibilidade de
    // QDialog::reject() (slot público na base); estreitar o acesso aqui quebraria
    // chamadas externas via DoctorLock& (o controle de acesso do C++ é pelo tipo
    // estático da expressão, não pelo tipo dinâmico).
    void reject() override;

signals:
    /**
     * @brief Emitido quando a calibração termina (caminho LEGADO, CAM++ síncrono).
     * @param threshold Sugestão de threshold para o VAD
     * @param embedding Amostra de voz (para diarização futura)
     */
    void calibracaoConcluida(float threshold, const std::vector<float>& embedding);

    /**
     * @brief Emitido quando a calibração NÃO pode iniciar (ID-189).
     *
     * Causa típica: há uma sessão de gravação em andamento (Foundation::estaAtiva())
     * usando o mesmo capturador — calibrar agora pararia a gravação da consulta.
     * @param motivo Mensagem sem PII, pronta para exibir ao médico.
     */
    void calibracaoIndisponivel(const QString& motivo);

    /**
     * @brief W-M3 T4: perfil de voz extraído via sidecar (modo "enroll") e persistido
     * com sucesso em RepositorioPerfilVoz. Contraparte do caminho NOVO (sidecar) para
     * calibracaoConcluida (caminho legado) — quem consome o perfil (Foundation, no
     * STOP) lê RepositorioPerfilVoz diretamente, não este sinal; ele serve só de
     * notificação para a UI (ex.: fechar o diálogo, mostrar toast).
     */
    void perfilVozCalibrado();

private slots:
    // Retorna true se a calibração iniciou; false se foi recusada (sessão ativa /
    // capturador ocupado / microfone indisponível / calibração anterior em
    // processamento — W-M3 T4). Slot invocável via metaobject.
    bool iniciarCalibracao();
    void processarAudio(const std::vector<int16_t>& amostras);
    void finalizar();

    // W-M3 T4: handlers do caminho NOVO (sidecar, modo "enroll" — assíncrono).
    void onPerfilVozExtraido(const PerfilVoz& perfil);
    void onPerfilVozFalhou(ErroSidecar erro);

private:
    void setupUi();

    QPushButton* btnIniciar_ = nullptr;
    QProgressBar* progresso_ = nullptr;
    QLabel* labelInstrucoes_ = nullptr;
    QLineEdit* nomeInput_ = nullptr;

    IAudioCaptura* capturador_ = nullptr;
    IMotorDiarizacao* motorDiarizacao_ = nullptr;
    IFoundation* foundation_ = nullptr;          // ID-189: raw não-owning (composition root)
    IAnalisadorPosSessao* analisador_ = nullptr; // W-M3 T4: raw não-owning (idem)
    // W-M3 T4: unique_ptr<tipo incompleto> — só o RepositorioPerfilVoz.hpp completo é
    // incluído em doctor_lock.cpp; o destrutor out-of-line (~DoctorLock() = default no
    // .cpp) é a key function que ancora essa deleção (mesmo padrão de ID-157).
    std::unique_ptr<RepositorioPerfilVoz> perfilRepo_;
    std::vector<float> bufferAudio_;
    int segundosRestantes_ = 5;
    float somaRMS_ = 0;
    int contagemFrames_ = 0;
    // ID-189: o capturador é compartilhado com a Foundation. Sem este guard, o slot
    // processarAudio() (ligado a amostrasProntas) acumularia áudio da CONSULTA no
    // bufferAudio_ mesmo sem calibração ativa — vazamento de PII (LGPD). Só consome
    // amostras entre um iniciarCalibracao() bem-sucedido e o finalizar().
    bool calibrando_ = false;
    // W-M3 T4: true enquanto o modo "enroll" do sidecar está em voo (entre finalizar()
    // despachar extrairPerfilVoz e a chegada de perfilVozExtraido/perfilVozFalhou).
    // Serve DOIS propósitos com UMA flag: (1) reentrância — iniciarCalibracao() recusa
    // uma nova tentativa enquanto esta está em curso; (2) diálogo fechado durante o
    // processamento (reject()) zera a flag, e os handlers ignoram o sinal tardio (LGPD:
    // uma calibração CANCELADA pelo usuário não deve persistir o perfil biométrico).
    bool processando_ = false;
    // W-M3 T4: caminho do WAV temporário de calibração enviado ao sidecar — apagado
    // (com zeroing, LGPD) em QUALQUER desfecho de onPerfilVozExtraido/onPerfilVozFalhou.
    QString wavTempPath_;
};
