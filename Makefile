NAME    := ircserv

CC      := c++
CFLAGS  := -Wall -Wextra -Werror -std=c++98 -g
RM      := rm -f

GREEN   := \033[0;32m
RED     := \033[0;31m
NC      := \033[0m

SRCDIR  := src
INCDIR  := include
OBJDIR  := objs

SRCS    := main.cpp \
           Server.cpp \
           Framing.cpp \
           ServerState.cpp \
		   Commands.cpp \
		   Channel.cpp \
		   IrcParser.cpp

OBJS    := $(addprefix $(OBJDIR)/, $(SRCS:.cpp=.o))
INC     := -I$(INCDIR)

all: $(NAME)

$(NAME): $(OBJS)
	@echo "$(GREEN)[Linking]$(NC) $@"
	@$(CC) $(CFLAGS) $(OBJS) -o $(NAME)

$(OBJDIR)/%.o: $(SRCDIR)/%.cpp | $(OBJDIR)
	@echo "$(GREEN)[Compiling]$(NC) $<"
	@$(CC) $(CFLAGS) $(INC) -c $< -o $@

$(OBJDIR):
	@mkdir -p $(OBJDIR)

clean:
	@echo "$(RED)[Cleaning objects]$(NC)"
	@$(RM) $(OBJS)
	@rmdir $(OBJDIR) 2>/dev/null || true

fclean: clean
	@echo "$(RED)[Cleaning binary]$(NC)"
	@$(RM) $(NAME)

re: fclean all

.PHONY: all clean fclean re
