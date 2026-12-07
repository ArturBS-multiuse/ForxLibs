// Anvil example — improved, testable version
// Slot Mux + Temper Models + manual hang loop
import "Anvil";
import "std";

var app Anvil = Anvil.create();

// Register routes (slot 0 = default)
Anvil.routeSet(app, 0, "default", "");
Anvil.routeSet(app, 1, "/", "GET");
Anvil.routeSet(app, 2, "/health", "GET");
Anvil.routeSet(app, 3, "/api/user", "POST");

// Temper Model
var userModel TemperModel = Anvil.modelCreate("User");
Anvil.modelAddField(userModel, "name", "string", 64, true);
Anvil.modelAddField(userModel, "email", "string", 128, true);
Anvil.modelAddField(userModel, "age", "int", 8, false);

func handleRequest(fd int) {
    if Anvil.parseRequest(fd) != 0 {
        Anvil.rawClose(fd);
        return;
    }

    var method string = Anvil.reqMethod();
    var path string = Anvil.reqPath();
    var slot int = Anvil.matchRoute(app, method, path);

    Anvil.resInit();

    if slot == 1 {
        // GET /
        Anvil.resStatus(200);
        Anvil.resSetHeader("Content-Type", "text/html; charset=utf-8");
        Anvil.resWrite("<h1>Anvil is tempered and running</h1>");
        var msg string = Anvil.reqQuery("msg");
        if msg != "" {
            Anvil.resWrite("<p>Received: ");
            Anvil.resWrite(msg);
            Anvil.resWrite("</p>");
        }
        trash msg;
    } else if slot == 2 {
        // GET /health
        Anvil.resStatus(200);
        Anvil.resSetHeader("Content-Type", "application/json");
        Anvil.resWrite("{\"ok\":true,\"engine\":\"Anvil\"}");
    } else if slot == 3 {
        // POST /api/user
        var raw string = Anvil.reqBody();
        var err string = Anvil.modelValidate(userModel, raw);
        if err != "" {
            Anvil.resStatus(400);
            Anvil.resSetHeader("Content-Type", "application/json");
            Anvil.resWrite("{\"error\":\"");
            Anvil.resWrite(err);
            Anvil.resWrite("\"}");
        } else {
            var clean string = Anvil.modelSanitize(userModel, raw);
            Anvil.resStatus(201);
            Anvil.resSetHeader("Content-Type", "application/json");
            Anvil.resWrite("{\"accepted\":true,\"tempered\":true}");
            trash clean;
        }
        trash err;
        trash raw;
    } else {
        // default
        Anvil.resStatus(404);
        Anvil.resSetHeader("Content-Type", "text/html; charset=utf-8");
        Anvil.resWrite("<h1>404: Not Found</h1>");
    }

    Anvil.resEnd();
    Anvil.resSend(fd);
    Anvil.rawClose(fd);

    trash method;
    trash path;
}

var listenerFd int = Anvil.serve(app, "127.0.0.1", 8080);
if listenerFd < 0 {
    std.println("Failed to start: " + Anvil.recentError(app));
    Anvil.printErrorList(app);
    trash app;
    return;
}

std.println("Anvil running on http://127.0.0.1:8080");
std.println("Try: curl http://127.0.0.1:8080/");
std.println("     curl http://127.0.0.1:8080/health");
std.println("     curl -X POST -d '{\"name\":\"Ana\",\"email\":\"a@b.c\"}' http://127.0.0.1:8080/api/user");

var healthy bool = true;
while healthy {
    if Anvil.isHealthy(app) {
        var client int = Anvil.hang(app);
        if client >= 0 {
            handleRequest(client);
        }
    } else {
        healthy = false;
        std.println("Anvil stopped: " + Anvil.recentError(app));
        Anvil.printErrorList(app);
    }
}

Anvil.shutdown(app);
Anvil.modelDestroy(userModel);
trash userModel;
trash app;
trash healthy;
std.println("Anvil shut down");
