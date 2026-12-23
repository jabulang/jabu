# Documentação da Jabu

Aqui tem tudo o que você precisa pra programar em Jabu, do primeiro `print` até colocar uma API no ar.

Os exemplos que começam com `fn main()` são programas completos. Copia, salva como `exemplo.jabu` e roda com `jabu run exemplo.jabu`.

## Aprendendo a linguagem

Se você está começando agora, vai na ordem:

1. [Começando](01-comecando.md): instalar e rodar o primeiro programa
2. [Valores e variáveis](02-valores.md): `let`, `var`, números, texto e contas
3. [Texto](03-texto.md): juntar, cortar, procurar e trocar pedaços de texto
4. [Decisões e repetições](04-controle.md): `if`, `while` e `for`
5. [Funções](05-funcoes.md): separar o código em pedaços com nome
6. [Listas e mapas](06-colecoes.md): guardar vários valores
7. [Structs](07-structs.md): criar seus próprios tipos
8. [Opcionais e erros](08-opcionais-e-erros.md): lidar com o que pode faltar ou dar errado
9. [Módulos e pacotes](09-modulos-e-pacotes.md): dividir em arquivos e usar código dos outros
10. [Memória](10-memoria.md): por que você não precisa liberar nada

## Biblioteca padrão

Já vem com a Jabu. É só dar `import`:

- [jabu/fs](std/fs.md): ler e escrever arquivos
- [jabu/time](std/time.md): hora atual e esperar
- [jabu/env](std/env.md): variáveis de ambiente, `.env` e argumentos
- [jabu/json](std/json.md): ler e montar JSON
- [jabu/http](std/http.md): criar uma API e chamar outras
- [jabu/ws](std/ws.md): WebSocket, pra bots e tempo real
- [jabu/term](std/term.md): teclas uma a uma, cores e cursor, pra menus e jogos no terminal
- [jabu/crypto](std/crypto.md): SHA-256, HMAC, base64, números aleatórios seguros, UUID e Ed25519
- [Funções com IA](std/ai.md): `fn f(x: int): str = ai "..."`, `ai.Client` e `import` do que não existe, com qualquer servidor compatível com a OpenAI
- [jabu/image](std/image.md): abrir, redimensionar, cortar e salvar imagens, e ler as cores dos pixels

## Guias

- [Criando uma API](guias/api.md)
- [Colocando no ar](guias/deploy.md): Discloud e Docker
- [Criando um pacote](guias/pacotes.md): publicar, foto e templates
- [Editores](guias/editores.md): erros e tipos no VS Code, Neovim, Helix e outros
- [Desempenho](guias/desempenho.md): a Jabu comparada com C, Go, Node, Bun e Python
