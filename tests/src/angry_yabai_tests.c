ANGRY_TEST(abortsWhenClientSendMessageReceivesNoArguments)
{
    pid_t pid = angry_fork();
    if (pid == 0) {
        close(2);
        char *args[] = { "yabai" };
        client_send_message(1, args);
        exit(0);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    ANGRY_ASSERT_ALL("expected client_send_message with 1 arg to exit 1",
                     WIFEXITED(status),
                     WEXITSTATUS(status) == 1);
}

ANGRY_TEST(printsVersionAndExitsInParseArguments)
{
    pid_t pid = angry_fork();
    if (pid == 0) {
        close(1);
        char *args[] = { "yabai", "--version" };
        parse_arguments(2, args);
        exit(1);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    ANGRY_ASSERT_ALL("expected --version to exit cleanly with 0",
                     WIFEXITED(status),
                     WEXITSTATUS(status) == 0);
}

struct client_test_daemon
{
    int sockfd;
    const char *reply;
    size_t length;
    bool read_request;
    size_t received;
};

static void *client_test_daemon_run(void *context)
{
    struct client_test_daemon *daemon = context;
    char buffer[4096];

    if (daemon->read_request) {
        for (;;) {
            ssize_t count = read(daemon->sockfd, buffer, sizeof(buffer));
            if (count <= 0) break;
            daemon->received += (size_t) count;
        }
    }

    for (size_t sent = 0; sent < daemon->length;) {
        ssize_t count = send(daemon->sockfd, daemon->reply + sent, daemon->length - sent, MSG_NOSIGNAL);
        if (count <= 0) break;
        sent += (size_t) count;
    }

    close(daemon->sockfd);
    return NULL;
}

struct client_test_result
{
    int status;
    char *output;
    char *errors;
};

static struct client_test_result client_test_exchange(const char *request, size_t size, struct client_test_daemon daemon)
{
    struct client_test_result result = {0};
    size_t output_size = 0, errors_size = 0;
    FILE *output = open_memstream(&result.output, &output_size);
    FILE *errors = open_memstream(&result.errors, &errors_size);

    int sockets[2] = { -1, -1 };
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0) {
        fclose(output);
        fclose(errors);
        return result;
    }
    daemon.sockfd = sockets[1];

    pthread_t thread;
    pthread_create(&thread, NULL, client_test_daemon_run, &daemon);
    result.status = client_exchange(sockets[0], request, size, output, errors);
    pthread_join(thread, NULL);
    close(sockets[0]);

    fclose(output);
    fclose(errors);
    return result;
}

static void client_test_free(struct client_test_result result)
{
    free(result.output);
    free(result.errors);
}

ANGRY_TEST(packsClientRequestAndPrintsFailureReply)
{
    char *argv[] = { "-m", "config", "debug_output" };
    size_t size = 0;
    char *request = client_request(array_count(argv), argv, &size);
    char expected[] = "\x15\x00\x00\x00" "config\0debug_output\0";
    bool packed = size == sizeof(expected) && request && memcmp(request, expected, sizeof(expected)) == 0;

    struct client_test_result exchange = client_test_exchange(request, size, (struct client_test_daemon) {
        .reply = "off\n", .length = 4, .read_request = true
    });
    bool success = exchange.status == EXIT_SUCCESS && strcmp(exchange.output, "off\n") == 0 && strcmp(exchange.errors, "") == 0;
    client_test_free(exchange);

    const char *failures = "deprecation warning: x\n\x07invalid key-value pair 'a'\n\x07invalid regex pattern 'b'\n";
    exchange = client_test_exchange(request, size, (struct client_test_daemon) {
        .reply = failures, .length = strlen(failures), .read_request = true
    });
    bool failed = exchange.status == EXIT_FAILURE &&
                  strcmp(exchange.output, "") == 0 &&
                  strcmp(exchange.errors, "deprecation warning: x\ninvalid key-value pair 'a'\ninvalid regex pattern 'b'\n") == 0;
    client_test_free(exchange);

    const char *bell = "{\"title\":\"a\x07\"}\n";
    exchange = client_test_exchange(request, size, (struct client_test_daemon) {
        .reply = bell, .length = strlen(bell), .read_request = true
    });
    bool marker_in_line = exchange.status == EXIT_SUCCESS && strcmp(exchange.output, bell) == 0;
    client_test_free(exchange);
    free(request);

    ANGRY_ASSERT_ALL("client must frame requests and route failure replies to errors without truncation",
                     packed, success, failed, marker_in_line);
}

ANGRY_TEST(readsLargeClientReplyAndSurvivesRefusedSend)
{
    size_t size = 0;
    size_t large = 1024 * 1024;
    char *reply = malloc(large);
    if (!reply) {
        ANGRY_ASSERT(false, "could not allocate a large reply buffer");
        return;
    }
    memset(reply, 'x', large);
    reply[large - 1] = '\n';

    char *argv[] = { "-m", "query", "--windows" };
    char *request = client_request(array_count(argv), argv, &size);
    struct client_test_result exchange = client_test_exchange(request, size, (struct client_test_daemon) {
        .reply = reply, .length = large, .read_request = true
    });
    bool received_all = exchange.status == EXIT_SUCCESS &&
                        exchange.output && strlen(exchange.output) == large &&
                        memcmp(exchange.output, reply, large) == 0;
    client_test_free(exchange);
    free(request);
    free(reply);

    char *long_argument = malloc(512 * 1024);
    if (!long_argument) {
        ANGRY_ASSERT(false, "could not allocate a long request argument");
        return;
    }
    memset(long_argument, 'a', 512 * 1024 - 1);
    long_argument[512 * 1024 - 1] = '\0';
    char *long_argv[] = { "-m", "rule", long_argument };
    request = client_request(array_count(long_argv), long_argv, &size);
    const char *refusal = "\x07request is longer than 64 KiB\n";
    exchange = client_test_exchange(request, size, (struct client_test_daemon) {
        .reply = refusal, .length = strlen(refusal), .read_request = false
    });
    bool refusal_printed = exchange.status == EXIT_FAILURE &&
                           strcmp(exchange.errors, "request is longer than 64 KiB\n") == 0;
    client_test_free(exchange);

    exchange = client_test_exchange(request, size, (struct client_test_daemon) { .read_request = false });
    bool failed_send = exchange.status == EXIT_FAILURE &&
                       strcmp(exchange.errors, "yabai-msg: failed to send data..\n") == 0;
    client_test_free(exchange);
    free(request);
    free(long_argument);

    ANGRY_ASSERT_ALL("client must read large replies whole and report refused sends",
                     received_all, refusal_printed, failed_send);
}
