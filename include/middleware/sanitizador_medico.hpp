#pragma once

#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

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
     * @brief Aplica regras de sanitização ao texto (pontuação + expansão de siglas)
     * @param texto Texto bruto da transcrição
     * @return Texto processado e corrigido
     *
     * @warning Inclui expansão de siglas, que é DESTRUTIVA para siglas curtas (≤2
     * letras) que colidem com palavras pt-BR comuns (DA/NA/EM/PE/...). NÃO é usada
     * no pipeline de transcrição (ID-325) — preservada para um futuro opt-in
     * controlado de expansão. Para o pipeline, use processarPontuacao().
     */
    QString processar(const QString& texto);

    /**
     * @brief Aplica APENAS a correção de pontuação/capitalização (sem expandir siglas)
     * @param texto Texto bruto da transcrição
     * @return Texto com pontuação normalizada e 1ª letra de cada frase capitalizada
     *
     * Versão não-destrutiva usada no pipeline (ID-325): normaliza ", "/". " após
     * pontuação, colapsa espaços duplos e capitaliza início de frase, SEM tocar nas
     * siglas (evita "dor na perna" → "dor Narcóticos Anônimos perna").
     */
    QString processarPontuacao(const QString& texto);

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
    QSet<QString> m_termosCustom; ///< termos protegidos (lowercase) com prioridade
    void carregarRegrasPadrao();
    void carregarSiglasJson();
    QString corrigirPontuacao(QString texto);
};
