// Forja manual server loop + Hard Modelling demonstration.
import "Forja";
import "std";

var app Forja = Forja.create();
var user HardModel = Forja.modelCreate("User");

Forja.routeSet(app, 1, "GET", "/");
Forja.routeSet(app, 2, "GET", "/health");
Forja.routeSet(app, 3, "POST", "/api/user");

Forja.modelAddField(user, "name", "string", 64, true, 0, 0);
Forja.modelAddField(user, "age", "int", 3, true, 0, 130);
Forja.modelAddField(user, "active", "bool", 5, false, 0, 1);

var listener int = Forja.listen(app, "127.0.0.1", 8080);
if listener < 0 {
    std.println("Forja failed: " + Forja.recentError(app));
    Forja.printErrorList(app);
} else {
    std.println("Forja listening on http://127.0.0.1:8080");
    std.println("Try GET /, GET /health, POST /api/user");
    var healthy bool = true;
    while healthy {
        if Forja.healthy(app) {
            var client int = Forja.hang(app);
            if client >= 0 {
                if Forja.parseRequest(client) == 0 {
                    var method string = Forja.requestMethod();
                    var path string = Forja.requestPath();
                    var slot int = Forja.matchRoute(app, method, path);
                    Forja.responseInit();
                    if slot == 1 {
                        Forja.responseStatus(200);
                        Forja.responseHeader("Content-Type", "text/html; charset=utf-8");
                        Forja.responseWrite("<h1>Forja is running</h1>");
                        var msg string = Forja.requestQuery("msg");
                        if msg != "" {
                            Forja.responseWrite("<p>Received: ");
                            Forja.responseWrite(Forja.sanitizeHtml(msg));
                            Forja.responseWrite("</p>");
                        }
                        trash msg;
                    } else if slot == 2 {
                        Forja.responseStatus(200);
                        Forja.responseHeader("Content-Type", "application/json");
                        Forja.responseWrite("{\\"ok\\":true,\\"engine\\":\\"Forja\\"}");
                    } else if slot == 3 {
                        if method != "POST" {
                            Forja.responseStatus(405);
                            Forja.responseWrite("Method Not Allowed");
                        } else {
                            var raw string = Forja.requestBody();
                            var problem string = Forja.modelValidate(user, raw);
                            if problem != "" {
                                Forja.responseStatus(400);
                                Forja.responseHeader("Content-Type", "text/plain; charset=utf-8");
                                Forja.responseWrite(problem);
                            } else {
                                Forja.responseStatus(201);
                                Forja.responseHeader("Content-Type", "application/json");
                                Forja.responseWrite("{\\"accepted\\":true}");
                            }
                            trash problem;
                            trash raw;
                        }
                    } else {
                        Forja.responseStatus(404);
                        Forja.responseWrite("Not Found");
                    }
                    Forja.responseEnd(client);
                    trash method;
                    trash path;
                } else {
                    Forja.responseInit();
                    Forja.responseStatus(400);
                    Forja.responseWrite("Bad Request");
                    Forja.responseEnd(client);
                    Forja.printErrorList(app);
                }
                Forja.rawClose(client);
            }
        } else {
            healthy = false;
            std.println("Forja stopped: " + Forja.recentError(app));
            Forja.printErrorList(app);
        }
    }
    Forja.shutdown(app);
}
Forja.modelDestroy(user);
trash user;
trash app;
trash healthy;
