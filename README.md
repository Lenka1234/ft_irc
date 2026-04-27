*This project has been created as part of the 42 curriculum by Afajnoro and Lhusarov*

### Description
This project is about developing a basic Internet Relay Chat (IRC) server using the C++ 98 standart. We are not developing client.
The goal of the project is to understand how network communication works at a low level by building a real-time messaging server. We use TCP/IP v4 protocol.
The server supports multiple simultaneus clients. It follows the IRC protocol and is compatible with standart IRC clients. Our reference client was Weechat.
Key features implemented in this project include:
- Multiple client connections using non-blocking sockets
- User registration using PASS, NICK, and USER commands
- Channel creation and membership management
- Private messaging between users (PRIVMSG)
- Channel messaging with broadcast support
- Channel modes and operator permissions
- Topic management and invitation handling
- Clean shutdown and disconnect handling
- Direct Client-to-Client (DCC) file transfer support (bonus)
- Chatbot (bonus)

### Compilation

Use the provided Makefile:

```bash
make
make re
make clean
make fclean
```
---

### Run the server

Start the IRC server with:

```bash
./ircserv <port> <password>
```

Where:

- `<port>` is the TCP port on which the server will listen
- `<password>` is the password required for IRC clients to connect

Example:

```bash
./ircserv 6667 1234
```

---

### Check that the server is listening

You can verify that the server is running with:

```bash
ss -lntp
```

or:

```bash
ss -lntp | grep 6667
```

---

## Instructions

### Connecting to the server

The project can be tested either with a real IRC client or with `nc`.

#### Debugging

Debug logging can be enabled or disabled in:

```text
Logger.hpp
```

You can modify the debug flag to control whether internal server messages
are printed during execution. This is useful for troubleshooting connection
issues, command handling, and protocol behavior.

### Using an IRC client

We mainly tested the server with:

- WeeChat
- HexChat
- Irssi


#### Run weechat
```text
weechat
```
### WeeChat setup

#### Add a server

```text
/server add <name> <ip_address>/<port>
```

Example:

```text
/server add local 127.0.0.1/6667
```

### Connect from another computer

At school, you can check your IP address using:

```bash
ip a
```
For a local wired connection, look for the ethernet interface, for example:

```text
enp0s31f6
```
Find its IPv4 address (e.g. 192.168.x.x).
Then you can connect from another computer in the same network using:

```bash
/server add <name> <IPv4 address/<port>>
```
---

### Disable ssl

Our server does not use SSL, so it must be turned off:

```text
/set irc.server.local.ssl off
```

---
#### Set profile

Before connecting to the IRC server, you need to configure a server profile in WeeChat.
```text
/set irc.server."server_name".nicks "nick"
/set irc.server."server_name".username "username"
/set irc.server."server_name".realname "realname"
```

#### Set password


```text
/set irc.server.local.password <password>
```

Example:

```text
/set irc.server.local.password 1234
```

---

#### Connect to the server

```text
/connect <name>
```

Example:

```text
/connect local
```

---

#### Disconnect from server

```text
/disconnect <name>
```

Example:

```text
/disconnect local
```

---

#### Remove server configuration

```text
/server del <name>
```

Example:

```text
/server del local
```

---

## Useful WeeChat commands

These commands help with navigation and debugging while testing the server.

### Show raw IRC communication

Useful for debugging protocol messages:

```text
/server raw
```

---

### List buffers

Shows all open buffers (servers, channels, private chats):

```text
/buffer list
```

Switch to a specific buffer:

```text
/buffer <number>

or

ctrl + n/p
```

---

### Set nickname

```text
/set irc.server.local.nicks "nickname"
```

Example:

```text
/set irc.server.local.nicks "anna"
```

---

### Improve buffer visibility

Show server buffer separately:

```text
/set irc.look.server_buffer independent
```

Enable buffer list:

```text
/set buflist.look.enabled on
```

Show buffer list bar:

```text
/bar show buflist
```

List available bars:

```text
/bar list
```

---

### Reconnect to server

```text
/disconnect local
/connect local
```

When using a real IRC client, commands are usually written with a `/` prefix, for example:

```text
/join #test
/msg bob hello
/quote MODE #test +i
/topic #test New topic
/invite bob #test
/kick #test bob
```

Use `/quote` when you want to send a raw IRC command directly to the server.

> Note: IRC clients automatically send some internal commands such as `CAP`, `PING`, or `MODE`.

---

### Using `nc`

Raw protocol testing can be done with:

```bash
nc -C 127.0.0.1 6667
```

The `-C` flag is required because IRC messages must end with `\r\n`.

For multi-client testing, open multiple terminals and connect one client per terminal.

Example registration flow:

```text
PASS 1234
NICK alice
USER alice 0 * :Alice
```

After registration, you can use commands such as:

```text
JOIN #test
PRIVMSG bob :hello
PRIVMSG #test :hello everyone
MODE #test +i
TOPIC #test :New topic
INVITE bob #test
KICK #test bob
```

---

## Implemented commands

The following commands are currently supported:

### Registration

- `PASS <password>`
- `NICK <nickname>`
- `USER <username> 0 * :<realname>`

---

### Messaging

- `PRIVMSG <nick> :<text>`
- `PRIVMSG #<channel> :<text>`

---

### Channels

- `JOIN #<channel>`
- `NAMES #<channel>`
- `TOPIC #<channel>`
- `TOPIC #<channel> :<new topic>`
- `INVITE <nick> #<channel>`
- `KICK #<channel> <nick> [:reason]`

---

### Modes

The following channel modes are implemented:

- `+i` / `-i` → enable / disable invite-only channel
- `+t` / `-t` → restrict / unrestrict topic changes to operators
- `+k <key>` / `-k` → set / remove channel password
- `+o <nick>` / `-o <nick>` → grant / remove operator privileges
- `+l <limit>` / `-l` → set / remove user limit

Examples:

```text
MODE #test +i
MODE #test +t
MODE #test +k secret
MODE #test +o bob
MODE #test +l 10
```

---

## Bonus features

### File transfer

The server supports file transfer compatible with standard IRC clients using DCC (Direct Client-to-Client).

Example:

```text
/dcc send <nick> <file>
```

The recipient can accept or decline the transfer in their IRC client.
In our case, all clients are running on the same machine. WeeChat usually downloads files to the home directory or to its default download location. We can check where WeeChat downloads files by running:

```text
/set xfer.file.download_path
```

To make testing easier, we can change the xfer setting to download files into the current directory:

```text
/set xfer.file.download_path .
```

---

### Bot

A bot feature is implemented as part of the bonus section. The bot can respond to specific commands and interact with users inside channels.

### Compilation

After server is compiled:

```bash
make bonus
```
---

### Run the bot

With the IRC server running, open a terminal and start bot with:

```bash
./trillian-astra 127.0.0.1 <port> <password>
```

Where:

- `<port>` is the TCP port on which the server will listen
- `<password>` is the password required for IRC clients to connect

## Commands

!help / !help <cmd>
!PRIVMSG $CHAN :!<cmd>
!welcome
!ping
!roll
!theme
!colors
!about
!uptime
!time
!stats
!rules
!fortune
!8ball
!motivation
!quiet
!invite
!kick

## Resources

The following resources were used during the development of this project:

### IRC Protocol and Networking

- IRC protocol specification (RFC 2812)
  https://www.rfc-editor.org/rfc/rfc2812.txt

- Modern IRC protocol documentation
  https://modern.ircdocs.horse/

- BeeJ's Guide to Network Programming
  https://beej.us/guide/bgnet/html/

- UNIX socket documentation (man pages)
https://man7.org/linux/man-pages/man2/socket.2.html

---

### IRC Clients

- WeeChat Documentation
  https://weechat.org/doc/

---

### Use of Artificial Intelligence

Artificial Intelligence tools were used as a supplementary learning aid during the development of this project.

AI was used for:

- Understanding IRC protocol concepts and networking behavior
- Clarifying C++ socket programming concepts
- Debugging runtime issues and interpreting error messages
- Explaining protocol flows (such as JOIN, MODE, and DCC file transfer)

All core logic, implementation decisions, and debugging validation were performed manually by the authors.
AI-generated suggestions were reviewed, adapted, and tested before being included in the final implementation.

