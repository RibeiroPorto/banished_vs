# Contribuindo com o Banished Reconstructed

## Regras Obrigatórias de Segurança e Clean-Room

1. **Nunca envie arquivos proprietários do jogo original:**
   - Jamais faça commit de `.exe`, `.dll`, `.pkg`, `.pkm`, `.sav`, `.crs`, `.str` ou qualquer asset extraído do *Banished* (pasta `Banished/`, `00_inbox/`, `02_projects/`, `04_dumps/`).
2. **Nunca envie chaves privadas, tokens ou credenciais:**
   - Jamais inclua chaves SSH (`id_rsa`, `id_ed25519`), tokens PAT do GitHub, arquivos `.env`, `.key`, `.pem` ou credenciais locais.
3. **Nunca envie artefatos de build ou ambientes virtuais:**
   - Mantenha fora do Git `reconstructed/build/`, `.venv/`, `tools/` e `__pycache__/`.

## Fluxo de Desenvolvimento e Validação

1. Compile em C++17 com `/W4` sem novos avisos (`cmake --build reconstructed/build --clean-first`).
2. Execute todas as 6 suítes de testes (`bani_tests` a `bani_tests6`) e os *smoke tests* (`bani_engine --smoke-test`, `bani_game --smoke-test`) antes de abrir um Pull Request.
3. Documente qualquer novo formato binário descoberto em `05_specs/` distinguindo claramente observações verificadas de inferências.
