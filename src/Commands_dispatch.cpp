/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands_dispatch.cpp                              :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 13:39:13 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/19 13:58:32 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Server.hpp"
#include "IrcParser.hpp"

#include <iostream>
#include <sstream>
#include <set>

/*
** standard IRC numeric reply line.
**
** Output shape:
**   :ircserv <code> <nick-or-*> <tail>\r\n
**
** Example:
**   :ircserv 461 azyabeth PASS :Not enough parameters\r\n
*/

static std::string makePrefix(const Client &cl)
{
    return ":" + cl.nick + "!" + cl.user + "@localhost";
}

static bool isMember(Channel &ch, int fd)
{
    return ch.members.find(fd) != ch.members.end();
}

static std::string makeNumeric(const Client &cl, int code, const std::string &tail)
{
    std::ostringstream oss; //string builder

    oss << ":ircserv ";

    if (code < 10)//pad numeric codes to 3 digits
        oss << "00";
    else if (code < 100)
        oss << "0";

    oss << code << " "; //code + separator space

    if (!cl.nick.empty())
        oss << cl.nick << " ";
    else
        oss << "* ";// otherwise '*' for unregistered clients

    oss << tail;// the rest: command name + message text
    oss << "\r\n"; // IRC line ending always in \r\n

    return oss.str();// return completed reply
}

void Server::processLine(Client &cl, const std::string &line)
{
    std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n"; // debug log

    IrcCommand cmd = IrcParser::parse(line); // parse into cmd + params (trailing ':' supported)
    if (cmd.cmd.empty())
        return;

    std::cout << "CMD=" << cmd.cmd;
    for (size_t i = 0; i < cmd.params.size(); ++i)
        std::cout << " [" << cmd.params[i] << "]";
    std::cout << "\n";

    // CAP negotiation is commonly sent by real clients (WeeChat/irssi)
    if (cmd.cmd == "CAP")
    {
        handleCap(cl, cmd);
        return;
    }

    // PING must work even before registration (clients use it to keep the connection alive)
    if (cmd.cmd == "PING")
    {
        pingCommand(cl, cmd);
        return;
    }

    // ---- QUIT ----
    if (cmd.cmd == "QUIT")
    {
        quitCommand(cl, cmd);
        return;
    }

    // ---- PASS ----
    if (cmd.cmd == "PASS")
    {
        passCommand(cl, cmd);
        return;
    }

    // ---- NICK ----
    if (cmd.cmd == "NICK")
    {
        nickCommand(cl, cmd);
        return;
    }

    // ---- USER ----
    if (cmd.cmd == "USER")
    {
        userCommand(cl, cmd);
        return;
    }

    //Registration Gate
    // After this point, only registered clients can use commands like JOIN/PRIVMS
    if (!cl.registered)
    {
        if (cmd.cmd != "PASS" && cmd.cmd != "NICK" && cmd.cmd != "USER")
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 451, ":You have not registered")); // ERR_NOTREGISTERED
            return;
        }
    }

    // ---- JOIN ----
    if (cmd.cmd == "JOIN")
    {
        joinCommand(cl, cmd);
        return;
    }

    // ---- TOPIC ----
    if (cmd.cmd == "TOPIC")
    {
        handleTopic(cl, cmd);
        return;
    }

    //---- MODE ----
    if (cmd.cmd == "MODE")
    {
        handleMode(cl, cmd);
        return;
    }

    //---INVITE---
    if (cmd.cmd == "INVITE")
    {
        inviteCommand(cl, cmd);
        return;
    }

    //--KICK---
    if (cmd.cmd == "KICK")
    {
        kickCommand(cl, cmd);
        return;
    }

    //---- PRIVMSG ----
    if (cmd.cmd == "PRIVMSG")
    {
        privmsgCommand(cl, cmd);
        return;
    }

    //----NOTICE---
    if (cmd.cmd == "NOTICE")
    {
        noticeCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "NAMES")
    {
        namesCommand(cl, cmd);
        return;
    }

    if (cmd.cmd == "PART")
    {
        partCommand(cl, cmd);
        return;
    }
}

//keeping debugs for now
void Server::tryRegister(Client &cl)
{
    std::cout << "[tryRegister] fd=" << cl.fd
              << " registered=" << cl.registered
              << " pass_ok=" << cl.pass_ok
              << " nick='" << cl.nick << "'"
              << " user='" << cl.user << "'"
              << "\n";

    if (cl.registered)
    {
        std::cout << "[tryRegister] already registered -> return\n";
        return;
    }

    if (cl.capActive)
        return;

    if (!cl.pass_ok)
    {
        std::cout << "[tryRegister] pass_ok is false -> return\n";
        return;
    }

    if (cl.nick.empty())
    {
        std::cout << "[tryRegister] nick empty -> return\n";
        return;
    }

    if (cl.user.empty())
    {
        std::cout << "[tryRegister] user empty -> return\n";
        return;
    }

    cl.registered = true;
    std::cout << "[tryRegister] SUCCESS -> registered=true, sending 001\n";

    enqueueToClient(cl.fd, ":ircserv 001 " + cl.nick + " :Welcome to the Internet Relay Network " + cl.nick + "\r\n");
}

void Server::pingCommand(Client &cl, const IrcCommand &cmd)
{
    std::string token = "";
    if (!cmd.params.empty())
        token = cmd.params[0];

    if (!token.empty())
        enqueueToClient(cl.fd, "PONG :" + token + "\r\n"); //typical PONG format
    else
        enqueueToClient(cl.fd, "PONG\r\n");
}

void Server::passCommand(Client &cl, const IrcCommand &cmd)
{
    if (cl.registered) // PASS after registration is not allowed
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 462, ":You may not reregister"));
        return;
    }

    if (cmd.params.size() < 1) // PASS needs one parameter
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "PASS :Not enough parameters"));
        return;
    }

    if (cmd.params[0] != _password) // wrong password
    {
        cl.pass_ok = false;
        enqueueToClient(cl.fd, makeNumeric(cl, 464, ":Password incorrect"));
        return;
    }

    cl.pass_ok = true;
    tryRegister(cl);
}

void Server::nickCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 431, ":No nickname given"));
        return;
    }

    std::string newNick = cmd.params[0]; // requested nickname

    if (newNick.empty())//empty string is not a valid nick
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 431, ":No nickname given"));
        return;
    }

    Client *other = _state.findClientByNick(newNick); //look up in current connected clients
    if (other && other->fd != cl.fd)//if someone else has that nick
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 433, newNick + " :Nickname is already in use"));
        return;
    }

    cl.nick = newNick;
    tryRegister(cl); //if PASS + USER already done, this will register and send 001
}

void Server::userCommand(Client &cl, const IrcCommand &cmd)
{
    if (cl.registered)// USER after registration is not allowed
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 462, ":You may not reregister"));
        return;
    }

    // USER <username> <mode> <unused> :<realname>
    // With IrcParser: params[0]=username, [1]=mode, [2]=unused, [3]=realname (trailing)
    if (cmd.params.size() < 4)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "USER :Not enough parameters"));
        return;
    }

    cl.user = cmd.params[0];//store username
    cl.realname = cmd.params[3];// store realname
    tryRegister(cl);//if PASS + NICK already done, this will register and send 001
}

void Server::quitCommand(Client &cl, const IrcCommand &cmd)
{
    // QUIT [:reason]
    int fd = cl.fd; // copy fd because cl may be erased

    std::string reason = "Client Quit";
    if (!cmd.params.empty() && !cmd.params[0].empty())
        reason = cmd.params[0];

    //if not registered (no nick), just disconnect silently.
    if (cl.nick.empty())
    {
        removeClient(fd);
        return;
    }

    std::string msg = makePrefix(cl) + " QUIT :" + reason + "\r\n";

    //send QUIT to everyone who shares a channel with this user
    std::set<int> targets;

    for (std::map<std::string, Channel>::iterator chit = _state.channels.begin();
         chit != _state.channels.end(); ++chit)
    {
        Channel &ch = chit->second;
        if (!isMember(ch, fd))
            continue;

        for (std::map<int, ChannelMember>::iterator mit = ch.members.begin();
             mit != ch.members.end(); ++mit)
        {
            int otherFd = mit->first;
            if (otherFd != fd)
                targets.insert(otherFd);
        }
    }

    for (std::set<int>::iterator it = targets.begin(); it != targets.end(); ++it)
        enqueueToClient(*it, msg);

    //remove the client from server state
    removeClient(fd);
}
