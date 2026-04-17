/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands.cpp                                       :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 22:13:27 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/17 10:23:48 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/Server.hpp"
#include "../include/IrcParser.hpp"
#include "../include/Logger.hpp"

/*
** standard IRC numeric reply line.
**
** Output shape:
**   :ircserv <code> <nick-or-*> <tail>\r\n
**
** Example:
**   :ircserv 461 azyabeth PASS :Not enough parameters\r\n
*/
// If a channel has members but no operators promote the first member, avoids channels getting stuck with nobody able to MODE/INVITE/KICK.)
static void ensureOneOperator(Channel &ch)
{
    if (ch.members.empty())
        return;

    for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
         it != ch.members.end(); ++it)
    {
        if (it->second.is_operator)
            return; // already has an operator
    }

    // promote the first member (lowest fd in the map)
    ch.members.begin()->second.is_operator = true;
}

static std::string makePrefix(const Client &cl)
{
    return ":" + cl.nick + "!" + cl.user + "@localhost";
}

static bool isMember(Channel &ch, int fd)
{
    return ch.members.find(fd) != ch.members.end();
}

static bool isOp(Channel &ch, int fd)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);
    if (it == ch.members.end())
        return false;
    return it->second.is_operator;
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

/*PRIVMSG MESSAGE BUILDER
When forwarding a message, clients expect the “prefix” :nick!user@host PRIVMSG target :text
We keep "localhost"*/

static std::string makePrivmsgWire(const Client &from, const std::string &target, const std::string &text)
{
    std::string prefix = ":" + from.nick + "!" + from.user + "@localhost"; //sender identity
    return prefix + " PRIVMSG " + target + " :" + text + "\r\n";//full IRC message line.
}

void Server::processLine(Client &cl, const std::string &line)
{
    //std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n"; // debug log
	LOG("fd=" << cl.fd << " LINE: [" << line << "]");

    IrcCommand cmd = IrcParser::parse(line); // parse into cmd + params (trailing ':' supported)
    if (cmd.cmd.empty())
        return;

    //std::cout << "CMD=" << cmd.cmd;
	LOG("CMD=" << cmd.cmd);
    for (size_t i = 0; i < cmd.params.size(); ++i)
        //std::cout << " [" << cmd.params[i] << "]";
		LOG(" [" << cmd.params[i] << "]");
    LOG("\n");

    // CAP negotiation is commonly sent by real clients (WeeChat/irssi). We’re not implementing CAP in mandatory part
    if (cmd.cmd == "CAP")
    {
        handleCap(cl, cmd);
        return;
    }

    // PING must work even before registration (clients use it to keep the connection alive)
    if (cmd.cmd == "PING")
    {
		pingCommand(cl, cmd);
		return ;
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
		return ;
    }

    // ---- NICK ----
    if (cmd.cmd == "NICK")
    {
        nickCommand(cl, cmd);
		return ;
    }

    // ---- USER ----
    if (cmd.cmd == "USER")
    {
        userCommand(cl, cmd);
		return ;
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
		return ;
    }

    // ---- TOPIC ----
    if (cmd.cmd == "TOPIC")
    {
        handleTopic(cl, cmd);
		return ;
    }

    //---- MODE ----
    if (cmd.cmd == "MODE")
    {
        handleMode(cl, cmd);
		return ;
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
		return ;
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
        return ;
    }
}

/**
 * @brief Complete client registration once all required fields are set.
 *
 * IRC clients must complete a registration phase before they are allowed
 * to use most server commands. According to the simplified rules used
 * in this server, a client becomes registered when the following fields
 * are valid:
 *
 * - PASS command was accepted (Client::pass_ok == true)
 * - a nickname was provided via the NICK command
 * - a username was provided via the USER command
 *
 * This function checks whether all required conditions are satisfied.
 * If they are, the client state is switched to registered and the server
 * sends the standard IRC welcome reply (numeric 001).
 *
 * The welcome message is not sent immediately with send(). Instead it is
 * appended to the client's output buffer using enqueueToClient(), so it
 * will be transmitted later by the poll-driven write queue mechanism.
 *
 * If the client is already registered, the function returns immediately.
 *
 * @param cl Reference to the Client structure being registered.
 *
 * @note This function is typically called after handling NICK and USER
 *       commands, because those commands provide the information needed
 *       to complete registration.
 * @note Once Client::registered becomes true, the client is allowed to
 *       join channels and use other IRC commands.
 */


//keeping debugs for now
void Server::tryRegister(Client &cl)
{
    //std::cout << "[tryRegister] fd=" << cl.fd
    //          << " registered=" << cl.registered
    //          << " pass_ok=" << cl.pass_ok
    //          << " nick='" << cl.nick << "'"
    //          << " user='" << cl.user << "'"
    //          << "\n";
	LOG("[tryRegister] fd=" << cl.fd << " registered=" << cl.registered << " pass_ok=" << cl.pass_ok
		<< " nick='" << cl.nick << "'" << " user='" << cl.user << "'"  << "\n";);

    if (cl.registered)
    {
        LOG("[tryRegister] already registered -> return\n");
        return;
    }

    if (cl.capActive)
		return;

    if (!cl.pass_ok)
    {
        LOG("[tryRegister] pass_ok is false -> return\n");
        return;
    }

    if (cl.nick.empty())
    {
        LOG("[tryRegister] nick empty -> return\n");
        return;
    }

    if (cl.user.empty())
    {
        LOG("[tryRegister] user empty -> return\n");
        return;
    }

    cl.registered = true;
    LOG("[tryRegister] SUCCESS -> registered=true, sending 001\n");

    enqueueToClient(cl.fd, ":ircserv 001 " + cl.nick +
        " :Welcome to the Internet Relay Network " + cl.nick + "\r\n");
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
        return;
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
        return;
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
        return;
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
        return;
    }

    static std::string trimWs(const std::string &s)
    {
        const std::string ws = " \t\r\n";
        std::string::size_type b = s.find_first_not_of(ws);
        if (b == std::string::npos)
            return "";
        std::string::size_type e = s.find_last_not_of   (ws);
        return s.substr(b, e - b + 1);
    }

	void Server::joinCommand(Client &cl, const IrcCommand &cmd)
	{
        if (cmd.params.size() < 1)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "JOIN :Not enough parameters"));
            return;
        }

        // JOIN <chan>{,<chan>} [<key>{,<key>}]
        std::string chans = cmd.params[0];
        std::string keys  = (cmd.params.size() >= 2 ? cmd.params[1] : "");

        std::vector<std::string> chanList;
        std::vector<std::string> keyList;

        // split channels
        {
            std::stringstream ss(chans);
            std::string item;
            while (std::getline(ss, item, ','))
            {
                chanList.push_back(item);
            }
        }

        // split keys
        if (!keys.empty())
        {
            std::stringstream ss(keys);
            std::string item;
            while (std::getline(ss, item, ','))
                keyList.push_back(item); // can be empty
        }

        // process each channel with its matching key (if any)
        for (std::size_t i = 0; i < chanList.size(); ++i)
        {
            std::string chan = trimWs(chanList[i]);
            if (chan.empty())
                continue;//handles JOIN #a,,#b

            std::string joinLine = "JOIN " + chan;

            if (i < keyList.size())
            {
                std::string key = trimWs(keyList[i]);
                if (!key.empty()) // handles JOIN #a,#b keyA,
                    joinLine += " " + key;
            }

            handleJoin(cl, joinLine);
        }
    }

void Server::partCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.empty())
    {
        enqueueToClient(cl.fd,
            ":ircserv 461 " + cl.nick + " PART :Not enough parameters\r\n");
        return;
    }

    std::string channelsParam = cmd.params[0];

    std::string partMsg;
    if (cmd.params.size() > 1)
        partMsg = cmd.params[1];

    std::stringstream ss(channelsParam);
    std::string chanName;

    while (std::getline(ss, chanName, ','))
    {
        chanName = trimWs(chanName);
        if (chanName.empty())
            continue;

        Channel *ch = findChannelOrReply(cl, chanName);
        if (!ch)
            continue;

        if (!requireMember(cl, *ch))
            continue;

        std::string msg = ":" + cl.nick + "!" + cl.user + "@localhost PART " + ch->name;
        if (!partMsg.empty())
            msg += " :" + partMsg;
        msg += "\r\n";

        broadcastToChannel(*ch, msg);

        ch->members.erase(cl.fd);

        ch->invited.erase(cl.nick);

        ensureOneOperator(*ch);

        if (ch->members.empty())
        {
            _state.channels.erase(ch->name);
        }
    }
}

void Server::inviteCommand(Client &cl, const IrcCommand &cmd)
{
    // INVITE <nick> <#channel>
    if (cmd.params.size() < 2)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "INVITE :Not enough parameters"));
        return;
    }

    std::string targetNick = cmd.params[0];
    std::string chan = cmd.params[1];

    Client *target = _state.findClientByNick(targetNick);
    if (!target)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, targetNick + " :No such nick/channel"));
        return;
    }

    Channel *ch = findChannelOrReply(cl, chan);
    if (!ch)
        return;

    if (!requireMember(cl, *ch))
        return;

    if (!requireOperator(cl, *ch))
        return;

    if (isMember(*ch, target->fd))
    {
        // 443 ERR_USERONCHANNEL
        enqueueToClient(cl.fd, makeNumeric(cl, 443, targetNick + " " + chan + " :is already on channel"));
        return;
    }

    // store invitation so +i JOIN can pass
    ch->invited.insert(targetNick);

    // send INVITE message to the target user
    enqueueToClient(target->fd,
        makePrefix(cl) + " INVITE " + targetNick + " " + chan + "\r\n");

    //341 RPL_INVITING back to inviter
    enqueueToClient(cl.fd, makeNumeric(cl, 341, targetNick + " " + chan));
}

void Server::kickCommand(Client &cl, const IrcCommand &cmd)
{
    // KICK <#channel> <nick> [:reason]
    if (cmd.params.size() < 2)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "KICK :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    std::string targetNick = cmd.params[1];
    std::string reason = (cmd.params.size() >= 3 ? cmd.params[2] : "Kicked");

    Channel *ch = findChannelOrReply(cl, chan);
    if (!ch)
        return;

    if (!requireMember(cl, *ch))
        return;

    if (!requireOperator(cl, *ch))
        return;

    Client *target = _state.findClientByNick(targetNick);
    if (!target)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, targetNick + " :No such nick/channel"));
        return;
    }

    if (!isMember(*ch, target->fd))
    {
        // 441 ERR_USERNOTINCHANNEL
        enqueueToClient(cl.fd,
            makeNumeric(cl, 441, targetNick + " " + chan + " :They aren't on that channel"));
        return;
    }

    // broadcast KICK before removing, so the target receives it too
    std::string msg = makePrefix(cl) + " KICK " + chan + " " + targetNick + " :" + reason + "\r\n";
    broadcastToChannel(*ch, msg);

    // remove member + clear invitation
    ch->members.erase(target->fd);
    ch->invited.erase(targetNick);

    ensureOneOperator(*ch);

    // if channel becomes empty, delete it
    if (ch->members.empty())
        _state.channels.erase(ch->name);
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

static std::string makeNoticeWire(const Client &from,
                                  const std::string &target,
                                  const std::string &text)
{
    return makePrefix(from) + " NOTICE " + target + " :" + text + "\r\n";
}

void Server::noticeCommand(Client &cl, const IrcCommand &cmd)
{
    // NOTICE <target> :text
    // do NOT send error replies (silent ignore)
    if (cmd.params.size() < 2)
        return;

    std::string target = cmd.params[0];
    std::string text   = cmd.params[1];

    if (target.empty() || text.empty())
        return;

    std::string wire = makeNoticeWire(cl, target, text);

    // channel notice
    if (!target.empty() && target[0] == '#')
    {
        Channel *ch = _state.getChannel(target);
        if (!ch)
            return;

        // in server, speaking to a channel requires membership
        // For NOTICE we enforce the same rule, but silently
        if (ch->members.find(cl.fd) == ch->members.end())
            return;

        for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
             it != ch->members.end(); ++it)
        {
            int memberFd = it->first;
            if (memberFd == cl.fd)
                continue;

            if (!_state.getClient(memberFd))
                continue;

            enqueueToClient(memberFd, wire);
        }
        if (cl.capEchoMessage)
                enqueueToClient(cl.fd, wire);
        return;
    }

    // user notice
    Client *dst = _state.findClientByNick(target);
    if (!dst)
        return;

    enqueueToClient(dst->fd, wire);
}

void Server::handleTopic(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "TOPIC :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    Channel *ch = _state.getChannel(chan);

    if (!ch)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
        return;
    }

    if (!isMember(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 442, chan + " :You're not on that channel"));
        return;
    }

    //topic: TOPIC #chan
    if (cmd.params.size() == 1)
    {
        if (ch->topic.empty())
            enqueueToClient(cl.fd, makeNumeric(cl, 331, chan + " :No topic is set"));
        else
            enqueueToClient(cl.fd, makeNumeric(cl, 332, chan + " :" + ch->topic));
        return;
    }

    //set topic: TOPIC #chan :new topic
    if (ch->topic_op_only && !isOp(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 482, chan + " :You're not channel operator"));
        return;
    }

    ch->topic = cmd.params[1];
    std::string msg = makePrefix(cl) + " TOPIC " + chan + " :" + ch->topic + "\r\n";
    broadcastToChannel(*ch, msg); // include sender (normal IRC behavior)
    return;
}

    void Server::handleMode(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    Channel *ch = _state.getChannel(chan);

    if (!ch)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
        return;
    }

    if (!isMember(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 442, chan + " :You're not on that channel"));
        return;
    }

    // MODE #chan
    if (cmd.params.size() == 1)
    {
        std::string modes = "+";
        if (ch->invite_only)
            modes += "i";
        if (ch->topic_op_only)
            modes += "t";
        if (ch->has_key)
            modes += "k";
        if (ch->user_limit >= 0)
            modes += "l";

        std::ostringstream tail;
        tail << chan << " " << modes;
        if (ch->has_key)
            tail << " " << ch->key;
        if (ch->user_limit >= 0)
            tail << " " << ch->user_limit;

        enqueueToClient(cl.fd, makeNumeric(cl, 324, tail.str()));
        return;
    }

    // set MODE #chan <modestring> [params...]
    if (!isOp(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 482, chan + " :You're not channel operator"));
        return;
    }

    std::string modeStr = cmd.params[1];
    if (modeStr.empty())
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return;
    }

    ModeContext ctx;

    for (std::size_t i = 0; i < modeStr.size(); ++i)
    {
        char c = modeStr[i];

        ModeStepResult signResult = handleModeSign(cl, c, ctx);
        if (signResult == MODE_ERROR)
            return;
        if (signResult == MODE_CONTINUE)
            continue;

        if (!applyModeChar(cl, *ch, cmd, chan, c, ctx))
            return;
    }

    if (ctx.outModes.empty() || ctx.outModes == "+" || ctx.outModes == "-")
        return;

    std::string msg = makePrefix(cl) + " MODE " + chan + " " + ctx.outModes;
    for (std::size_t j = 0; j < ctx.outArgs.size(); ++j)
        msg += " " + ctx.outArgs[j];
    msg += "\r\n";

    broadcastToChannel(*ch, msg);
}

    Server::ModeStepResult Server::handleModeSign(
    Client &cl,
    char c,
    ModeContext &ctx)
    {
        if (c == '+' || c == '-')
        {
            ctx.sign = c;
            return MODE_CONTINUE;
        }

        if (ctx.sign != '+' && ctx.sign != '-')
        {
            enqueueToClient(cl.fd,
                makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
            return MODE_ERROR;
        }

        if (ctx.outSign != ctx.sign)
        {
            ctx.outModes += ctx.sign;
            ctx.outSign = ctx.sign;
        }

        return MODE_APPLY;
}

bool Server::applyModeChar(Client &cl, Channel &ch, const IrcCommand &cmd,
    const std::string &chan, char c, ModeContext &ctx)
{
    switch (c)
    {
        case 'i':
            return applyInviteOnlyMode(ch, ctx);
        case 't':
            return applyTopicMode(ch, ctx);
        case 'k':
            return applyKeyMode(cl, ch, cmd, ctx);
        case 'l':
            return applyLimitMode(cl, ch, cmd, ctx);
        case 'o':
            return applyOperatorMode(cl, ch, cmd, chan, ctx);
        default:
            enqueueToClient(cl.fd,
                makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
            return false;
    }
}

bool Server::applyInviteOnlyMode(Channel &ch, ModeContext &ctx)
{
    ch.invite_only = (ctx.sign == '+');
    ctx.outModes += 'i';
    return true;
}

bool Server::applyTopicMode(Channel &ch, ModeContext &ctx)
{
    ch.topic_op_only = (ctx.sign == '+');
    ctx.outModes += 't';
    return true;
}

bool Server::applyKeyMode(Client &cl, Channel &ch,
        const IrcCommand &cmd, ModeContext &ctx)
{
    if (ctx.sign == '+')
    {
        if (ctx.argi >= cmd.params.size())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        ch.has_key = true;
        ch.key = cmd.params[ctx.argi];
        ctx.outModes += 'k';
        ctx.outArgs.push_back(cmd.params[ctx.argi]);
        ++ctx.argi;
        return true;
    }

    ch.has_key = false;
    ch.key.clear();
    ctx.outModes += 'k';
    return true;
}

bool Server::applyLimitMode(Client &cl, Channel &ch,
        const IrcCommand &cmd, ModeContext &ctx)
{
    if (ctx.sign == '+')
    {
        if (ctx.argi >= cmd.params.size())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        int lim = std::atoi(cmd.params[ctx.argi].c_str());
        if (lim <= 0)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        ch.user_limit = lim;
        ctx.outModes += 'l';
        ctx.outArgs.push_back(cmd.params[ctx.argi]);
        ++ctx.argi;
        return true;
    }

    ch.user_limit = -1;
    ctx.outModes += 'l';
    return true;
}

bool Server::applyOperatorMode(Client &cl, Channel &ch,
    const IrcCommand &cmd, const std::string &chan, ModeContext &ctx)
{
    if (ctx.argi >= cmd.params.size())
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return false;
    }

    std::string nick = cmd.params[ctx.argi];
    Client *target = _state.findClientByNick(nick);

    if (!target || !isMember(ch, target->fd))
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 441, nick + " " + chan + " :They aren't on that channel"));
        return false;
    }

    _state.setOperator(ch, target->fd, (ctx.sign == '+'));
    ctx.outModes += 'o';
    ctx.outArgs.push_back(nick);
    ++ctx.argi;
    return true;
}
void Server::privmsgCommand(Client &cl, const IrcCommand &cmd)
    {
    if (cmd.params.size() < 2) // PRIVMSG needs target + text
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "PRIVMSG :Not enough parameters"));
        return;
    }

        std::string target = cmd.params[0]; //first param is target (nick or #channel)
        std::string text   = cmd.params[1]; //second param is message text

        //build the message line
        std::string wire = makePrivmsgWire(cl, target, text);
        //channel message (target begins with '#')
        if (!target.empty() && target[0] == '#')
        {
            Channel *ch = _state.getChannel(target);//look up the channel
            if (!ch)
            {
                enqueueToClient(cl.fd, makeNumeric(cl, 403, target + " :No such channel"));
                return;
            }

            //sender must be a member to talk in the channel
            if (ch->members.find(cl.fd) == ch->members.end())
            {
                enqueueToClient(cl.fd, makeNumeric(cl, 404, target + " :Cannot send to channel"));
                return;
            }
            //forward to every other channel member
            //for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
            //     it != ch->members.end(); ++it)
            //{
            //    int memberFd = it->first;//member socket fd

            //    if (memberFd == cl.fd)//skip sender
            //        continue;

            //    //skip if client object vanished
            //    if (!_state.getClient(memberFd))
            //        continue;

            //    enqueueToClient(memberFd, wire);//message to member
            //}
			for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
    		it != ch->members.end(); ++it)
			{
				int memberFd = it->first;

				if (!_state.getClient(memberFd))
					continue;

				// skip sender only if echo-message disabled
				if (memberFd == cl.fd && !cl.capEchoMessage)
					continue;

				enqueueToClient(memberFd, wire);
			}
            return;
        }

        //direct message to a nick
        Client *dst = _state.findClientByNick(target); //find recipient by nick
        if (!dst)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 401, target + " :No such nick/channel"));
            return;
        }
        enqueueToClient(dst->fd, wire);//queue the DM to the recipient
        if (cl.capEchoMessage && dst->fd != cl.fd)
                enqueueToClient(cl.fd, wire);
        return;
    }

	void Server::namesCommand(Client &cl, const IrcCommand &cmd)
	{
		if (cmd.params.empty())
			return;

		std::string channelName = cmd.params[0];

		std::map<std::string, Channel>::iterator it =
		_state.channels.find(channelName);

		if (it == _state.channels.end())
		{
			enqueueToClient(cl.fd,
				":ircserv 366 " + cl.nick + " " + channelName +
				" :End of /NAMES list.\r\n");
			return;
		}
		sendNamesReply(cl, it->second);
	}


Channel *Server::findChannelOrReply(Client &cl, const std::string &chan)
{
	Channel *ch = _state.getChannel(chan);
	if (!ch)
	{
		enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
		return NULL;
	}
	return ch;
}
bool Server::requireMember(Client &cl, Channel &ch)
{
	if (!isMember(ch, cl.fd))
	{
		enqueueToClient(cl.fd,
			makeNumeric(cl, 442, ch.name + " :You're not on that channel"));
		return false;
	}
	return true;
}

bool Server::requireOperator(Client &cl, Channel &ch)
{
    if (!isOp(ch, cl.fd))
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 482,
            ch.name + " :You're not channel operator"));
        return false;
    }
    return true;
}




