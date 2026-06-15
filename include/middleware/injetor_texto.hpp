#pragma once

#include <QObject>
#include <QString>
#include <QtDBus/QtDBus>
#include <memory>

class QTimer;

/**
 * @class InjetorTexto
 * @brief Injeta texto transcrito no campo de entrada ativo via Wayland/KWin.
 *
 * Camada: Middleware
 * Responsabilidade: automação de escrita ("digitação") no sistema.
 *
 * Estratégia (Wayland-native, DBus exclusivo `org.kde.KWin.FakeInput`):
 * o FakeInput só envia keycodes evdev de baixo nível — impróprio para texto
 * Unicode arbitrário (acentos PT-BR, dead-keys, dependência de layout). A via
 * robusta é colar via clipboard + Ctrl+V sintético. Para conformidade LGPD, o
 * conteúdo é marcado com `x-kde-passwordManagerHint: secret` para que o klipper
 * NÃO arquive a PII médica no histórico, e o clipboard é restaurado logo após
 * a colagem, removendo a PII da área de transferência.
 */
class InjetorTexto : public QObject {
    Q_OBJECT
public:
    explicit InjetorTexto(QObject* parent = nullptr);
    ~InjetorTexto() override;

    /**
     * @brief Injeta uma string no campo ativo (clipboard + Ctrl+V).
     * @param texto Conteúdo a ser inserido. Vazio = no-op. Acima de
     *        kTamanhoMaxTexto caracteres é rejeitado (CWE-770).
     */
    void injetarTexto(const QString& texto);

    /// Teto de tamanho do texto injetável (CWE-770: Allocation of Resources
    /// Without Limits). Acima disso a injeção é rejeitada com aviso, evitando
    /// alocar/copiar payloads arbitrários no clipboard do SO.
    static constexpr int kTamanhoMaxTexto = 100'000;

    /// @return true se o backend FakeInput foi detectado e autenticado.
    bool disponivel() const { return m_dbusDisponivel; }

private:
    void enviarTecla(quint32 keycode, bool pressed);
    void colarViaClipboard(const QString& texto);
    void restaurarClipboard();

    bool m_dbusDisponivel = false;
    std::unique_ptr<QDBusInterface> m_fakeInput;
    QTimer* m_restoreTimer = nullptr;
    QString m_clipboardBackup;
    bool m_restaurePendente = false;
};
