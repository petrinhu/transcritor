#pragma once

#include <QStringList>

/**
 * @brief Port: enumeração de dispositivos de captura de áudio do sistema (ID-184).
 *
 * Camada: Foundation (porta consumida pelo Frontend — AudioPage do SetupWizard —
 * e implementada pelo Backend CapturadorAudio).
 *
 * SEGREGADA de IAudioCaptura por ISP: enumerar os microfones disponíveis no SO é
 * uma CONSULTA de capacidade, distinta do CONTROLE do ciclo de captura
 * (iniciar/parar/pausar). Misturá-las forçaria todo mock de captura a implementar
 * a enumeração (e vice-versa).
 *
 * Interface PURA (NÃO QObject): não declara sinais — é consulta síncrona. Assim o
 * concreto (CapturadorAudio, que já é QObject via IAudioCaptura) a herda sem violar
 * a proibição do Qt de herança múltipla de QObject, e dispensa .cpp âncora.
 *
 * Retorna QStringList (descrições legíveis) e não QList<QAudioDevice> de propósito:
 * QAudioDevice é detalhe de Qt Multimedia (infra). A Foundation não deve vazar esse
 * tipo, e a UI só precisa das descrições para popular o combo de seleção.
 */
class IDispositivosAudio {
public:
    virtual ~IDispositivosAudio() = default;

    /// Descrições dos dispositivos de entrada de áudio compatíveis (pode ser vazia
    /// em ambiente sem microfone, ex.: CI headless). Não lança.
    [[nodiscard]] virtual QStringList listaDispositivos() const = 0;
};
