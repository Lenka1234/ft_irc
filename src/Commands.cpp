/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands.cpp                                       :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 22:13:27 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/20 12:05:50 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/Server.hpp"
#include "../include/IrcParser.hpp"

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
    // std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n"; // debug log

    IrcCommand cmd = IrcParser::parse(line); // parse into cmd + params (trailing ':' supported)
    if (cmd.cmd.empty())
        return;

    // CAP negotiation is commonly sent by real clients (WeeChat/irssi). We’re not implementing CAP in mandatory part
    if (cmd.cmd == "CAP")
        return;

    // PING must work even before registration (clients use it to keep the connection alive)
    if (cmd.cmd == "PING")
    {
		pingCommand(cl, cmd);
		return ;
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


    //---- PRIVMSG ----
     if (cmd.cmd == "PRIVMSG")
    {
        privmsgCommand(cl, cmd);
		return ;
    }

		if (cmd.cmd == "NAMES")
		{
			namesCommand(cl, cmd);
			return;
		}
}


// /**
//  * @brief Parse and dispatch a single IRC command line received from a client.
//  *
//  * This function receives one complete IRC message (without the "\r\n"
//  * terminator) extracted by the framing layer and decides how to handle it.
//  * The command is identified by checking the prefix of the line and then
//  * dispatching the request to the corresponding handler.
//  *
//  * Currently supported commands:
//  * - PASS : verifies the server password
//  * - NICK : stores the client's nickname
//  * - USER : stores username and real name
//  * - JOIN : adds the client to a channel
//  * - PING : replies with PONG to keep the connection alive
//  * - CAP  : ignored (capability negotiation not implemented)
//  *
//  * For the registration phase:
//  * - PASS sets Client::pass_ok if the password matches
//  * - NICK and USER store identity fields
//  * - after NICK or USER, tryRegister() is called to check whether the
//  *   client now satisfies the registration conditions
//  *
//  * Commands are handled sequentially and only the first matching handler
//  * is executed. If the command is not recognized, it is silently ignored.
//  *
//  * @param cl   Reference to the Client object that sent the command.
//  * @param line One complete IRC command line without the trailing "\r\n".
//  *
//  * @note The function assumes that the line has already been extracted
//  *       by the framing layer and therefore represents a complete IRC
//  *       message.
//  * @note PING responses are queued using enqueueToClient() so they are
//  *       sent later by the write queue mechanism.
//  */
// void Server::processLine(Client &cl, const std::string &line)
// {
// 	std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n";

// 	if (line.compare(0, 5, "PASS ") == 0)
// 	{
// 		std::string pass = line.substr(5);
// 		if (pass == _password)
// 			cl.pass_ok = true;
// 		return;
// 	}

// 	if (line.compare(0, 5, "NICK ") == 0)
// 	{
// 		cl.nick = line.substr(5);
// 		tryRegister(cl);
// 		return;
// 	}

// 	if (line.compare(0, 5, "USER ") == 0)
// 	{
// 		// USER <username> 0 * :<realname>
// 		std::istringstream iss(line);
// 		std::string cmd;
// 		std::string username;
// 		std::string mode;
// 		std::string unused;

// 		iss >> cmd >> username >> mode >> unused;
// 		cl.user = username;

// 		std::string rest;
// 		std::getline(iss, rest);

// 		if (!rest.empty() && rest[0] == ' ')
// 			rest.erase(0, 1);
// 		if (!rest.empty() && rest[0] == ':')
// 			rest.erase(0, 1);

// 		cl.realname = rest;

// 		tryRegister(cl);
// 		return;
// 	}

// 	if (line.compare(0, 5, "JOIN ") == 0)
// 		{
// 			handleJoin(cl, line);
// 			return;
// 		}

// 	if (line.compare(0, 7, "CAP LS ") == 0)
// 	{
// 		return;
// 	}
// 	if (line.compare(0, 5, "PING ") == 0)
// 		{
// 			enqueueToClient(cl.fd, "PONG " + line.substr(5) + "\r\n");
// 			return;
// 		}
// }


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

	void Server::joinCommand(Client &cl, const IrcCommand &cmd)
	{
        if (cmd.params.size() < 1)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "JOIN :Not enough parameters"));
            return;
        }

        //"JOIN #chan"
        std::string joinLine = "JOIN " + cmd.params[0];
        if (cmd.params.size() >= 2)
            joinLine += " " + cmd.params[1]; // pass key along if given

        handleJoin(cl, joinLine);
        return;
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

	void Server::handleMode(Client &cl, IrcCommand &cmd)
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

        //MODE #chan
        if (cmd.params.size() == 1)
        {
            std::string modes = "+";
            if (ch->invite_only)     modes += "i";
            if (ch->topic_op_only)   modes += "t";
            if (ch->has_key)         modes += "k";
            if (ch->user_limit >= 0) modes += "l";

            std::ostringstream tail;
            tail << chan << " " << modes;
            if (ch->has_key) tail << " " << ch->key;
            if (ch->user_limit >= 0) tail << " " << ch->user_limit;

            enqueueToClient(cl.fd, makeNumeric(cl, 324, tail.str()));
            return;
        }

        //set MODE #chan <modestring> [params...]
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

        std::size_t argi = 2;// where mode parameters start
        char sign = 0;
        char outSign = 0; // sign in output string
        std::string outModes; // modes applied
        std::vector<std::string> outArgs; // params used

        for (std::size_t i = 0; i < modeStr.size(); ++i)
        {
            char c = modeStr[i];

            if (c == '+' || c == '-')
            {
                sign = c;
                continue;
            }

            if (sign != '+' && sign != '-')
            {
                enqueueToClient(cl.fd, makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
                return;
            }

            if (outSign != sign)
            {
                outModes += sign;
                outSign = sign;
            }

            if (c == 'i')
            {
                ch->invite_only = (sign == '+');
                outModes += 'i';
                continue;
            }

            if (c == 't')
            {
                ch->topic_op_only = (sign == '+');
                outModes += 't';
                continue;
            }

            if (c == 'k')
            {
                if (sign == '+')
                {
                    if (argi >= cmd.params.size())
                    {
                        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
                        return;
                    }
                    ch->has_key = true;
                    ch->key = cmd.params[argi];
                    outModes += 'k';
                    outArgs.push_back(cmd.params[argi]);
                    ++argi;
                }
                else
                {
                    ch->has_key = false;
                    ch->key.clear();
                    outModes += 'k';
                }
                continue;
            }

            if (c == 'l')
            {
                if (sign == '+')
                {
                    if (argi >= cmd.params.size())
                    {
                        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
                        return;
                    }
                    int lim = std::atoi(cmd.params[argi].c_str());
                    if (lim <= 0)
                    {
                        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
                        return;
                    }
                    ch->user_limit = lim;
                    outModes += 'l';
                    outArgs.push_back(cmd.params[argi]);
                    ++argi;
                }
                else
                {
                    ch->user_limit = -1;
                    outModes += 'l';
                }
                continue;
            }

            if (c == 'o')
            {
                if (argi >= cmd.params.size())
                {
                    enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
                    return;
                }

                std::string nick = cmd.params[argi];
                Client *target = _state.findClientByNick(nick);
                if (!target || !isMember(*ch, target->fd))
                {
                    enqueueToClient(cl.fd, makeNumeric(cl, 441, nick + " " + chan + " :They aren't on that channel"));
                    return;
                }

                _state.setOperator(*ch, target->fd, (sign == '+'));
                outModes += 'o';
                outArgs.push_back(nick);
                ++argi;
                continue;
            }

            enqueueToClient(cl.fd, makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
            return;
        }

        if (outModes.empty() || outModes == "+" || outModes == "-")
            return;

        std::string msg = makePrefix(cl) + " MODE " + chan + " " + outModes;
        for (std::size_t j = 0; j < outArgs.size(); ++j)
        msg += " " + outArgs[j];
        msg += "\r\n";

        broadcastToChannel(*ch, msg);
        return;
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
            for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
                 it != ch->members.end(); ++it)
            {
                int memberFd = it->first;//member socket fd

                if (memberFd == cl.fd)//skip sender
                    continue;

                //skip if client object vanished
                if (!_state.getClient(memberFd))
                    continue;

                enqueueToClient(memberFd, wire);//message to member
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
