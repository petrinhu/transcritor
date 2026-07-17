# tools/eval - harness de medição DER/cpWER/WER

Mede qualidade de diarização (DER, via `pyannote.metrics`) e de transcrição (WER/cpWER, via
`jiwer`) de forma isolada do resto do app: Python puro, CPU, venv fora do repo
(`/var/tmp/transcritor-eval-venv`, nunca dentro de `IDrive`/cloud-sync).

## Uso

```bash
/var/tmp/transcritor-eval-venv/bin/python tools/eval/medir.py der --ref ref.rttm --hyp hyp.rttm
/var/tmp/transcritor-eval-venv/bin/python tools/eval/medir.py wer --ref ref.txt --hyp hyp.txt
```

## WER real do ditado (pendente)

`ref.txt` já existe em `~/.local/share/transcritor-golden/voz_ditado_psiquiatria_2026-07-16.ref.txt`,
mas não há ainda um `.hyp.txt` (transcrição do app rodada sobre o mesmo áudio) no golden. Quando
houver, rodar:

```bash
/var/tmp/transcritor-eval-venv/bin/python tools/eval/medir.py wer \
  --ref ~/.local/share/transcritor-golden/voz_ditado_psiquiatria_2026-07-16.ref.txt \
  --hyp ~/.local/share/transcritor-golden/voz_ditado_psiquiatria_2026-07-16.hyp.txt
```

Registrar o resultado no `.groundtruth.md` do golden (fora do repo). Nunca colar texto
transcrito de voz real aqui dentro.

## DER real da conversa (pendente de anotação do líder)

Ainda não existe anotação turno-a-turno (`inicio_s fim_s falante`) de
`voz_conversa_2falantes_2026-07-16.wav`; hoje o `.groundtruth.md` do golden só tem o número de
falantes (3) e a nota de que há overlap. Quando a anotação chegar:

1. Salvar o texto anotado (formato `parse_anotacao`, uma linha por turno:
   `inicio_s fim_s falante`, `#` para comentário) em algum lugar FORA do repo (ex.: junto do
   golden). É dado biométrico (timing de voz real), nunca entra no git.
2. Gerar o RTTM de referência:
   ```bash
   /var/tmp/transcritor-eval-venv/bin/python -c "
   from tools.eval.anotacao import parse_anotacao, para_rttm
   with open('/caminho/anotacao.txt') as f:
       turnos = parse_anotacao(f.read())
   print(para_rttm(turnos, 'voz_conversa_2falantes_2026-07-16'))
   " > /caminho/ref.rttm
   ```
3. Gerar `hyp.rttm` rodando o pyannote (reusar `/var/tmp/transcritor-spike/diar_only.py` no
   container do spike, com `num_speakers=3` e também em modo auto: os dois números importam).
4. `medir.py der --ref /caminho/ref.rttm --hyp /caminho/hyp.rttm` e registrar o DER (auto e
   forçado) no `.groundtruth.md` do golden e na memória do projeto.
