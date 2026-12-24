<!-- description: jabu/crypto: SHA-256, HMAC, base64, hex, números aleatórios seguros, UUID e assinaturas Ed25519, sem instalar nada. -->
# jabu/crypto: hashes, assinaturas e números aleatórios

```
import jabu/crypto
```

Tudo aqui é escrito em C dentro da Jabu, então funciona igual no Linux, no Windows e no Mac, sem instalar nada.

## Hashes

Um hash transforma qualquer texto num código de tamanho fixo. O mesmo texto sempre dá o mesmo código, e não tem como voltar do código pro texto.

| Função | O que dá |
|---|---|
| `crypto.sha256(texto)` | 64 dígitos hex. Use esse se não souber qual |
| `crypto.sha512(texto)` | 128 dígitos hex |
| `crypto.sha1(texto)` | 40 dígitos hex, só pra APIs antigas |
| `crypto.md5(texto)` | 32 dígitos hex, só pra APIs antigas |

O SHA-1 e o MD5 já foram quebrados. Use eles só quando uma API pedir ou pra conferir arquivo, nunca pra segurança.

```jabu
import jabu/crypto

fn main() {
    print(crypto.sha256("olá"))
}
```

## HMAC: provando quem mandou

O HMAC é um hash que só quem tem a chave consegue fazer. Serviços que mandam webhook (GitHub, Stripe, Mercado Pago) assinam o que mandam assim, e você confere fazendo a mesma conta:

```jabu
import jabu/crypto

fn veio_do_github(segredo: str, corpo: str, assinatura: str): bool {
    let esperado = "sha256=" + crypto.hmac_sha256(segredo, corpo)
    return crypto.equal(esperado, assinatura)
}

fn main() {
    print(veio_do_github("meu-segredo", "\{\"ok\": true}", "sha256=abc"))
}
```

Tem também `crypto.hmac_sha512` e `crypto.hmac_sha1`.

Pra comparar segredos, use `crypto.equal(a, b)` em vez de `==`. Ele sempre olha o texto inteiro, então o tempo da comparação não entrega onde está a diferença.

## Base64 e hex

| Função | O que faz |
|---|---|
| `crypto.base64(texto)` | `"olá"` vira `"b2zDoQ=="` |
| `crypto.base64url(texto)` | base64 pra URL, com `-` e `_` e sem o `=` (o JWT usa) |
| `crypto.from_base64(texto)` | volta pro texto, lê os dois tipos |
| `crypto.hex(texto)` | `"oi"` vira `"6f69"` |
| `crypto.from_hex(texto)` | volta pro texto |

O `from_base64` e o `from_hex` podem falhar, se o texto não for base64 ou hex:

```jabu
import jabu/crypto

fn main() {
    let texto = crypto.from_base64("b2zDoQ==") catch "inválido"
    print(texto)
}
```

## Números aleatórios

Esses vêm do sistema e servem pra segurança: token de login, código de verificação, senha temporária.

| Função | O que dá |
|---|---|
| `crypto.random_hex(bytes)` | bytes aleatórios em hex: `random_hex(32)` dá 64 dígitos |
| `crypto.random_int(menor, maior)` | um número entre os dois, contando os dois |
| `crypto.uuid()` | um UUID novo: `"1b4e28ba-2fa1-41d2-883f-0016d3cca427"` |

```jabu
import jabu/crypto

fn main() {
    let codigo = crypto.random_int(100000, 999999)
    print("seu código: {codigo}")
    print("token: {crypto.random_hex(32)}")
}
```

## Ed25519: as interações do Discord

O Discord assina cada interação (botão, comando de barra) que manda pro seu servidor HTTP, e você precisa conferir a assinatura antes de responder. A chave pública fica no painel do app, e a assinatura e o horário vêm nos cabeçalhos `X-Signature-Ed25519` e `X-Signature-Timestamp`:

```jabu
import jabu/crypto

fn assinatura_ok(chave_publica: str, horario: str, corpo: str, assinatura: str): bool {
    return crypto.ed25519_verify(chave_publica, horario + corpo, assinatura) catch false
}

fn main() {
    let chave = "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"
    print(assinatura_ok(chave, "", "r", "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"))
}
```

O `ed25519_verify` dá `true` ou `false`, e só dá erro se a chave pública não tiver 64 dígitos hex. Se a assinatura não bater, responda com 401.

## Sobre bytes: SCRAM, JWT e protocolos

As funções acima recebem e devolvem texto, e o hash sai em hex. Protocolos de login (o SCRAM do PostgreSQL e do MongoDB) e assinaturas precisam do resultado em bytes de verdade, que podem ter o byte zero. Pra eles tem as versões com [bytes](bytes.md):

```jabu
import jabu/bytes
import jabu/crypto

fn main() {
    let chave = crypto.pbkdf2_sha256(bytes.from_text("senha"), bytes.from_text("sal"), 4096) catch bytes.new()
    print(chave.hex())
    let assinatura = crypto.hmac_sha256_bytes(chave, bytes.from_text("mensagem"))
    print(assinatura.base64())
    print(crypto.random_bytes(16).hex())
}
```

| Função | O que dá |
|---|---|
| `crypto.sha256_bytes(b)`, `sha1_bytes`, `md5_bytes` | o hash em bytes |
| `crypto.hmac_sha256_bytes(chave, b)`, `hmac_sha1_bytes` | o HMAC em bytes |
| `crypto.pbkdf2_sha256(senha, sal, iterações, tamanho)` | uma chave a partir de uma senha, lenta de propósito |
| `crypto.random_bytes(n)` | n bytes aleatórios e seguros |

O PBKDF2 é lento de propósito: quanto mais iterações, mais difícil quebrar uma senha roubada. Pra guardar senha de usuário, use pelo menos 100 mil iterações e um sal aleatório por usuário.
