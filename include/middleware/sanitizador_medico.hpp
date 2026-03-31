#ifndef SANITIZADOR_MEDICO_HPP
#define SANITIZADOR_MEDICO_HPP

#include <QString>
#include <QMap>
#include <QRegularExpression>

/**
 * @class SanitizadorMedico
 * @brief Processa e corrige o texto transcrito para padrões médicos
 * 
 * Camada: Middleware
 * Responsabilidade: Reparo de texto, expansão de siglas e sanitização básica
 */
class SanitizadorMedico {
public:
    SanitizadorMedico();
    ~SanitizadorMedico() = default;

    /**
     * @brief Aplica regras de sanitização ao texto
     * @param texto Texto bruto da transcrição
     * @return Texto processado e corrigido
     */
    QString processar(const QString& texto);

private:
    QMap<QString, QString> m_dicionarioSiglas;
    void carregarRegrasPadrao();
    void carregarSiglasJson();
    QString corrigirPontuacao(QString texto);
};

#endif // SANITIZADOR_MEDICO_HPP
