# jabu/net: TCP e UDP

```
import jabu/net
```

Pra falar com qualquer coisa que não é HTTP nem WebSocket: banco de dados, Redis, servidor de jogo, e-mail, seu próprio protocolo. O que vai e vem são [bytes](bytes.md).

## Conectando

```
import jabu/net

fn main() {
    let redis = net.connect("localhost", 6379) catch e {
        print(e)
        return
    }
    redis.write_text("PING\r\n") catch e { print(e) }
    let resposta = redis.read_line() catch e {
        print(e)
        return
    }
    print(resposta)    // +PONG
    redis.close()
}
```

`connect` espera até 10 segundos. Pra mudar, passe o tempo em milissegundos: `net.connect("db", 5432, 3000)`.

## Lendo

TCP é um fluxo de bytes: uma mensagem pode chegar em pedaços, ou duas juntas. Por isso tem três jeitos de ler, e o que sobrar fica guardado pra próxima leitura:

| Função | O que dá |
|---|---|
| `c.read()` | o que chegou, assim que chegar alguma coisa |
| `c.read_exact(n)` | exatamente n bytes, esperando todos |
| `c.read_line()` | até o próximo `\n`, sem o `\r\n` (protocolos de texto) |

```
import jabu/bytes
import jabu/net

// uma mensagem com o tamanho na frente, em 4 bytes
fn mensagem(c: net.Conn): str ! str {
    let tamanho = c.read_exact(4)?.u32(0)?
    return c.read_exact(tamanho)?.text()?
}
```

Todas esperam até 30 segundos. Passe outro tempo como último argumento: `c.read_line(5000)`. Se o outro lado fechar a conexão, a leitura dá erro dizendo isso.

## Conexão segura (TLS)

```
let db = net.connect("meu-banco.exemplo.com", 5432, tls: true) catch e {
    print(e)
    return
}
```

O certificado do servidor é conferido: se não for válido pra aquele nome, a conexão nem abre. Um servidor seu com certificado próprio (um banco na sua rede, por exemplo) não passa nessa conferência; pra ele existe `verify: false`, que continua criptografando mas aceita qualquer certificado. Nunca use isso pra um site na internet. Alguns protocolos começam sem TLS e pedem pra trocar no meio (PostgreSQL, MySQL, SMTP). Pra esses, conecte normal e chame `c.start_tls("meu-banco.exemplo.com")` quando o protocolo mandar.

O TLS usa o OpenSSL que vem no Linux e no macOS (no macOS, `brew install openssl@3`) e o Schannel, que já vem no Windows. A Jabu só procura o TLS quando uma conexão pede, então um programa que não usa TLS não precisa de nada disso.

## Servidor

```
import jabu/net

fn main() {
    let servidor = net.listen(7000) catch e {
        print(e)
        return
    }
    print("esperando na porta 7000")
    while true {
        if let cliente = net.accept(servidor) {
            print("chegou {cliente.peer()}")
            let linha = cliente.read_line() catch "?"
            cliente.write_text("você disse: {linha}\n") catch e { print(e) }
            cliente.close()
        }
    }
}
```

`net.listen(7000)` aceita conexões de qualquer endereço da máquina. Enquanto testa, prefira `net.listen(7000, "127.0.0.1")`, que só aceita da própria máquina.

## Vários clientes de uma vez

Um servidor que lê de um cliente fica parado até ele mandar alguma coisa. Pra atender vários ao mesmo tempo sem threads, `wait_any` espera o primeiro que tiver novidade:

```
import jabu/net

fn main() {
    let servidor = net.listen(7000, "127.0.0.1") catch e {
        print(e)
        return
    }
    var clientes: [net.Conn] = []
    while true {
        let quem = net.wait_any(servidor, clientes) ?? -2
        if quem == -2 {
            continue
        }
        if quem == -1 {
            if let novo = net.accept(servidor, 0) {
                clientes.add(novo)
            }
            continue
        }
        let c = clientes[quem]
        let linha = c.read_line() catch e {
            c.close()
            clientes.remove(quem)
            continue
        }
        for outro in clientes {
            outro.write_text("{linha}\n") catch e {}
        }
    }
}
```

`-1` quer dizer que um cliente novo está esperando; um número é a posição do cliente que mandou alguma coisa. `net.wait(conexões)` faz o mesmo sem servidor, pra quem é cliente de várias conexões.

## UDP

UDP manda pacotes soltos, sem conexão: é o que DNS, jogos e voz usam. Um pacote pode se perder ou chegar fora de ordem, e quem usa decide o que fazer.

```
import jabu/bytes
import jabu/net

fn main() {
    let socket = net.udp() catch e {
        print(e)
        return
    }
    socket.send_to("127.0.0.1", 9000, bytes.from_text("oi")) catch e { print(e) }
    let pacote = socket.receive(2000) catch e {
        print(e)
        return
    }
    print("{pacote.host}:{pacote.port} mandou {pacote.data.length()} bytes")
}
```

`net.udp()` pega uma porta livre, bom pra cliente. Pra receber numa porta conhecida, `net.udp(9000)`. Na internet, mantenha os pacotes abaixo de uns 1200 bytes.

## Resumo

| Função | O que faz |
|---|---|
| `net.connect(host, porta, tempo, tls, verify)` | abre uma conexão TCP |
| `c.write(bytes)`, `c.write_text(t)` | manda tudo |
| `c.read(tempo)`, `c.read_exact(n, tempo)`, `c.read_line(tempo)` | lê |
| `c.start_tls(host, verify)`, `c.is_tls()` | TLS no meio da conexão |
| `c.peer()` | quem está do outro lado |
| `c.close()` | fecha |
| `net.listen(porta, host)` | servidor TCP |
| `net.accept(servidor, tempo)` | o próximo cliente, ou `none` |
| `net.wait(conexões, tempo)`, `net.wait_any(servidor, conexões, tempo)` | espera a primeira com novidade |
| `servidor.stop()` | para de aceitar |
| `net.udp(porta, host)` | socket UDP |
| `u.send_to(host, porta, bytes)`, `u.receive(tempo)` | manda e recebe pacotes |
| `u.close_udp()` | fecha |
