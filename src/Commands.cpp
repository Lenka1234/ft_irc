/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands.cpp                                       :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 22:13:27 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/13 22:39:58 by afajnoro         ###   ########.fr       */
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

    // CAP negotiation is commonly sent by real clients (WeeChat/irssi). We’re not implementing CAP in mandatory part
    if (cmd.cmd == "CAP")
        return;

    // PING must work even before registration (clients use it to keep the connection alive)
    if (cmd.cmd == "PING")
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

    //if the client isn’t registered yet, only allow PASS/NICK/USER (+ PING/CAP handled above)
    if (!cl.registered && cmd.cmd != "PASS" && cmd.cmd != "NICK" && cmd.cmd != "USER")
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 451, ":You have not registered")); // ERR_NOTREGISTERED
        return;
    }

    // ---- PASS ----
    if (cmd.cmd == "PASS")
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

    // ---- NICK ----
    if (cmd.cmd == "NICK")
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

    // ---- USER ----
    if (cmd.cmd == "USER")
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

    // ---- JOIN ----
    if (cmd.cmd == "JOIN")
    {
        if (cmd.params.size() < 1)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "JOIN :Not enough parameters"));
            return;
        }
        //"JOIN #chan"
        handleJoin(cl, "JOIN " + cmd.params[0]);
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
void Server::tryRegister(Client &cl)
{
	if (cl.registered)
		return;

	if (!cl.pass_ok)
		return;

	if (cl.nick.empty())
		return;

	if (cl.user.empty())
		return;

	cl.registered = true;

	enqueueToClient(cl.fd, ":ircserv 001 " + cl.nick +
		" :Welcome to the Internet Relay Network " + cl.nick + "\r\n");

}

