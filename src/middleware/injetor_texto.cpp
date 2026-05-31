#include "middleware/injetor_texto.hpp"

#include <QClipboard>
#include <QDBusError>
#include <QDebug>
#include <QGuiApplication>
#include <QMimeData>
#include <QTimer>

namespace {
// Keycodes evdev (linux/input-event-codes.h) — FakeInput espera o código bruto.
constexpr quint32 kKeyLeftCtrl = 29;  // KEY_LEFTCTRL
constexpr quint32 kKeyV        = 47;  // KEY_V

// Janela (ms) entre colar e restaurar o clipboard: tempo para o app de destino
// processar o Ctrl+V de forma assíncrona antes de devolvermos o conteúdo original.
constexpr int kRestaurarDelayMs = 400;
}  // namespace

InjetorTexto::InjetorTexto(QObject* parent) : QObject(parent) {
    m_fakeInput = std::make_unique<QDBusInterface>(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/org/kde/KWin/FakeInput"),
        QStringLiteral("org.kde.KWin.FakeInput"),
        QDBusConnection::sessionBus(), this);

    if (m_fakeInput->isValid()) {
        m_dbusDisponivel = true;
        // FakeInput exige autenticação por conexão antes de aceitar eventos.
        m_fakeInput->call(QStringLiteral("authenticate"),
                          QStringLiteral("Transcritor Medico"),
                          QStringLiteral("Inserir texto transcrito no campo ativo"));
        qInfo() << "InjetorTexto: FakeInput detectado e autenticado (Wayland/KWin).";
    } else {
        qWarning() << "InjetorTexto: FakeInput indisponível —"
                   << m_fakeInput->lastError().message();
    }

    m_restoreTimer = new QTimer(this);
    m_restoreTimer->setSingleShot(true);
    m_restoreTimer->setInterval(kRestaurarDelayMs);
    connect(m_restoreTimer, &QTimer::timeout, this, &InjetorTexto::restaurarClipboard);
}

InjetorTexto::~InjetorTexto() {
    // Garante que nenhuma PII médica fique no clipboard se destruído com restauro pendente.
    if (m_restaurePendente)
        restaurarClipboard();
}

void InjetorTexto::injetarTexto(const QString& texto) {
    if (texto.isEmpty())
        return;
    // CWE-770: rejeita payloads excessivos na borda, antes de alocar QMimeData
    // ou tocar o clipboard do SO. Fail-fast e independente de backend.
    if (texto.size() > kTamanhoMaxTexto) {
        qWarning() << "InjetorTexto: texto rejeitado (tamanho" << texto.size()
                   << "> 100000 — CWE-770)";
        return;
    }
    if (!m_dbusDisponivel) {
        qWarning() << "InjetorTexto: injeção indisponível (FakeInput ausente).";
        return;
    }
    colarViaClipboard(texto);
}

void InjetorTexto::enviarTecla(quint32 keycode, bool pressed) {
    if (!m_dbusDisponivel)
        return;
    m_fakeInput->call(pressed ? QStringLiteral("keyboardKeyPress")
                              : QStringLiteral("keyboardKeyRelease"),
                      keycode);
}

void InjetorTexto::colarViaClipboard(const QString& texto) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) {
        qWarning() << "InjetorTexto: clipboard indisponível.";
        return;
    }

    // Backup apenas no início de uma rajada (se um restauro ainda não rodou),
    // para não capturar nossa própria PII como "conteúdo original".
    if (!m_restaurePendente) {
        const QMimeData* atual = clip->mimeData();
        m_clipboardBackup = atual ? atual->text() : QString();
    }

    // LGPD: hint para o klipper NÃO arquivar PII médica no histórico do clipboard.
    auto* mime = new QMimeData();
    mime->setText(texto);
    mime->setData(QStringLiteral("x-kde-passwordManagerHint"),
                  QByteArrayLiteral("secret"));
    clip->setMimeData(mime);  // clipboard assume ownership

    // Ctrl+V sintético via FakeInput (press Ctrl, press V, release V, release Ctrl).
    enviarTecla(kKeyLeftCtrl, true);
    enviarTecla(kKeyV, true);
    enviarTecla(kKeyV, false);
    enviarTecla(kKeyLeftCtrl, false);

    m_restaurePendente = true;
    m_restoreTimer->start();  // reinicia a janela de restauração a cada injeção
}

void InjetorTexto::restaurarClipboard() {
    if (QClipboard* clip = QGuiApplication::clipboard()) {
        if (m_clipboardBackup.isEmpty()) {
            clip->clear();
        } else {
            // ID-182/LGPD: o conteúdo restaurado pode conter PII e, mesmo que não,
            // o histórico do klipper não deve arquivar o que passou pela injeção.
            // Repor com o mesmo hint "secret" da colagem (colarViaClipboard) mantém
            // a marcação consistente — setText() cru perderia o hint e o klipper
            // arquivaria o conteúdo restaurado no histórico persistente.
            auto* mime = new QMimeData();
            mime->setText(m_clipboardBackup);
            mime->setData(QStringLiteral("x-kde-passwordManagerHint"),
                          QByteArrayLiteral("secret"));
            clip->setMimeData(mime);  // clipboard assume ownership
        }
    }
    m_clipboardBackup.clear();  // remove a cópia da PII da memória do injetor
    m_restaurePendente = false;
}
