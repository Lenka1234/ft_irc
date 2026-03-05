#include "../include/Server.hpp"

Server::Server(int port, const std::string &password)
	: _port(port), _password(password), _server_fd(-1)
{
}

Server::~Server()
{
	if (_server_fd >= 0)
		close(_server_fd);
}

void Server::initSocket()
{
	_server_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (_server_fd < 0)
	{
		std::cerr << "Error: socket creation failed\n";
		exit(1);
	}

	int opt = 1;
	if (setsockopt(_server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
	{
		std::cerr << "Error: setsockopt failed\n";
		exit(1);
	}

	if (fcntl(_server_fd, F_SETFL, O_NONBLOCK) < 0)
	{
		std::cerr << "Error: fcntl failed\n";
		exit(1);
	}

	memset(&_serverAddr, 0, sizeof(_serverAddr));

	_serverAddr.sin_family = AF_INET;
	_serverAddr.sin_addr.s_addr = INADDR_ANY;
	_serverAddr.sin_port = htons(_port);

	if (bind(_server_fd, (struct sockaddr *)&_serverAddr, sizeof(_serverAddr)) < 0)
	{
		std::cerr << "Error: bind failed\n";
		exit(1);
	}

	if (listen(_server_fd, SOMAXCONN) < 0)
	{
		std::cerr << "Error: listen failed\n";
		exit(1);
	}

	pollfd pfd;
	pfd.fd = _server_fd;
	pfd.events = POLLIN;
	pfd.revents = 0;

	_pollFds.push_back(pfd);

	std::cout << "Server listening on port " << _port << std::endl;
}

void Server::start()
{
	while (true)
	{
		int ret = poll(&_pollFds[0], _pollFds.size(), -1);
		if (ret < 0)
		{
			if (errno == EINTR)
				continue;
			std::cerr << "poll failed: " << strerror(errno) << "\n";
			break;
		}

		if (_pollFds[0].revents & POLLIN)
			acceptClient();

		for (size_t i = 1; i < _pollFds.size(); ++i)
		{
			int fd = _pollFds[i].fd;

			if (_pollFds[i].revents & (POLLHUP | POLLERR | POLLNVAL))
			{
				removeClient(fd);
				--i;
				continue;
			}

			if (_pollFds[i].revents & POLLIN)
			{
				handleClient(fd);
				if (i < _pollFds.size() && _pollFds[i].fd != fd)
					--i;
			}
		}
	}
}

bool Server::popLine(std::string &buffer, std::string &line)
{
	std::string::size_type pos = buffer.find("\r\n");
	if (pos == std::string::npos)
		return false;

	line = buffer.substr(0, pos);
	buffer.erase(0, pos + 2);
	return true;
}

void Server::handleClient(int fd)
{
	std::map<int, Client>::iterator it = _state.clients.find(fd);
	if (it == _state.clients.end())
	{
		removeClient(fd);
		return;
	}

	Client &cl = it->second;

	char buf[513];
	memset(buf, 0, sizeof(buf));

	int n = recv(fd, buf, 512, 0);
	if (n == 0)
	{
		std::cout << "Client disconnected fd=" << fd << "\n";
		removeClient(fd);
		return;
	}
	if (n < 0)
	{
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return;

		std::cerr << "recv error fd=" << fd << ": " << strerror(errno) << "\n";
		removeClient(fd);
		return;
	}

	cl.inbuf.append(buf, n);

	std::string line;
	while (popLine(cl.inbuf, line))
	{
		std::cout << "fd=" << fd << " LINE: [" << line << "]\n";

		std::string echo = line + "\r\n";
		(void)send(fd, echo.c_str(), echo.size(), 0);

		// later instead of echo _dispatcher.dispatch(cl, line);
	}
}

void Server::acceptClient()
{
	while (true)
	{
		struct sockaddr_in clientAddr;
		socklen_t len = sizeof(clientAddr);

		int client_fd = accept(_server_fd, (struct sockaddr *)&clientAddr, &len);
		if (client_fd < 0)
		{
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				break;
			std::cerr << "accept failed: " << strerror(errno) << "\n";
			break;
		}

		if (fcntl(client_fd, F_SETFL, O_NONBLOCK) < 0)
		{
			std::cerr << "fcntl(O_NONBLOCK) client failed\n";
			close(client_fd);
			continue;
		}

		pollfd pfd;
		pfd.fd = client_fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		_pollFds.push_back(pfd);

		_state.clients.insert(std::make_pair(client_fd, Client(client_fd)));

		std::cout << "New client connected fd=" << client_fd << "\n";

		const std::string hello = ":ircserv NOTICE * :connected\r\n";
		(void)send(client_fd, hello.c_str(), hello.size(), 0);
	}
}

void Server::removeClient(int fd)
{
	close(fd);

	for (size_t i = 0; i < _pollFds.size(); ++i)
	{
		if (_pollFds[i].fd == fd)
		{
			_pollFds.erase(_pollFds.begin() + i);
			break;
		}
	}

	_state.clients.erase(fd);
}
