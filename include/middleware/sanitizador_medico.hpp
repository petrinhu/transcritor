#pragma once

#include <QString>
#include <QStringList>
#include <QMap>
#include <QSet>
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

    /**
     * @brief Carrega termos customizados que o médico adicionou via Wizard.
     *
     * Origem (Frontend/Wizard): GerenciadorDicionario::listarMedicamentos() /
     * listarSiglas(). Recebe apenas a QStringList já materializada — o
     * Sanitizador (Middleware) NÃO depende de como o dicionário persiste/lê
     * (DIP: a leitura de arquivo é detalhe do GerenciadorDicionario).
     *
     * Prioridade: termos custom têm precedência sobre as siglas padrão do
     * resources/ — são protegidos da expansão automática (ex.: um medicamento
     * cujo nome contenha uma sigla padrão não é desfigurado).
     *
     * Nota LGPD: medicamentos/siglas técnicas NÃO são PII; é vocabulário, não
     * dado de paciente. Nenhum termo é logado.
     *
     * @param termos Lista de medicamentos e/ou siglas customizadas.
     */
    void carregarDicionarioCustom(const QStringList& termos);

private:
    QMap<QString, QString> m_dicionarioSiglas;
    QSet<QString> m_termosCustom;  ///< termos protegidos (lowercase) com prioridade
    void carregarRegrasPadrao();
    void carregarSiglasJson();
    QString corrigirPontuacao(QString texto);
};

