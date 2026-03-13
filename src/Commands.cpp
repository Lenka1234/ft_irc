#include "../include/Server.hpp"

/**
 * @brief Parse and dispatch a single IRC command line received from a client.
 *
 * This function receives one complete IRC message (without the "\r\n"
 * terminator) extracted by the framing layer and decides how to handle it.
 * The command is identified by checking the prefix of the line and then
 * dispatching the request to the corresponding handler.
 *
 * Currently supported commands:
 * - PASS : verifies the server password
 * - NICK : stores the client's nickname
 * - USER : stores username and real name
 * - JOIN : adds the client to a channel
 * - PING : replies with PONG to keep the connection alive
 * - CAP  : ignored (capability negotiation not implemented)
 *
 * For the registration phase:
 * - PASS sets Client::pass_ok if the password matches
 * - NICK and USER store identity fields
 * - after NICK or USER, tryRegister() is called to check whether the
 *   client now satisfies the registration conditions
 *
 * Commands are handled sequentially and only the first matching handler
 * is executed. If the command is not recognized, it is silently ignored.
 *
 * @param cl   Reference to the Client object that sent the command.
 * @param line One complete IRC command line without the trailing "\r\n".
 *
 * @note The function assumes that the line has already been extracted
 *       by the framing layer and therefore represents a complete IRC
 *       message.
 * @note PING responses are queued using enqueueToClient() so they are
 *       sent later by the write queue mechanism.
 */
void Server::processLine(Client &cl, const std::string &line)
{
	std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n";

	if (line.compare(0, 5, "PASS ") == 0)
	{
		std::string pass = line.substr(5);
		if (pass == _password)
			cl.pass_ok = true;
		return;
	}

	if (line.compare(0, 5, "NICK ") == 0)
	{
		cl.nick = line.substr(5);
		tryRegister(cl);
		return;
	}

	if (line.compare(0, 5, "USER ") == 0)
	{
		// USER <username> 0 * :<realname>
		std::istringstream iss(line);
		std::string cmd;
		std::string username;
		std::string mode;
		std::string unused;

		iss >> cmd >> username >> mode >> unused;
		cl.user = username;

		std::string rest;
		std::getline(iss, rest);

		if (!rest.empty() && rest[0] == ' ')
			rest.erase(0, 1);
		if (!rest.empty() && rest[0] == ':')
			rest.erase(0, 1);

		cl.realname = rest;

		tryRegister(cl);
		return;
	}

	if (line.compare(0, 5, "JOIN ") == 0)
		{
			handleJoin(cl, line);
			return;
		}

	if (line.compare(0, 7, "CAP LS ") == 0)
	{
		return;
	}
	if (line.compare(0, 5, "PING ") == 0)
		{
			enqueueToClient(cl.fd, "PONG " + line.substr(5) + "\r\n");
			return;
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

