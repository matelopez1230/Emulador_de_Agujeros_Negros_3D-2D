#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <iostream>
#define _USE_MATH_DEFINES
#include <cmath>
#include <sstream>
#include <iomainp>
#include <cstring>
#include <chrono>
#include <fstream>
#include <sstream>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
using namespace glm;
using namespace std;
using clock = std::chrono::high_resolution_clock;

// variables presentes en el modelo

double  lastprinttime   = 0.0;
int     framescount     = 0;
double  c               = 299792458.0; // velocidad de la luz en m/s
double  G               = 6.67430e-11; // constante de gravitación
struct  ray;
bool    Gravity            = false;

struct Camera {
    // centrar en el origen
    vect3   target        = vect3(0.0f, 0.0f, 0.0f); 
    float   radius        = 6.34194e10f;
    float   minradius     = 1e10f;
    
    float   azimuth       = 0.0f; 
    float   elevation     = M_PI / 2.0F; 

    float   orbitSpeed    = 0.01f;
    float   panSpeed      = 0.01f;
    double  zoomSpeed     = 25e9f;

    bool    dragging      = false;
    bool    panning       = false;
    bool    moving        = false;
    double  lastX         = 0.0, 
            lastY         = 0.0;


    vec3   position() {
        float clampedElevation = clamp(elevation,0.01f,float(M_PI)-0.01f);
        return vec3(
            radius * sin(clampedElevation) * cos(azimuth),
            radius * cos(clampedElevation),
            radius * sin(clampedElevation) * sin(azimuth)
        );
    }

    void update() {
        target = vec3(0.0f, 0.0f, 0.0f);
        if (dragging | panning) {
            moving        = true;
        } else {
            moving        = false;
        }   
    }

    void processMouseMove(double x, double y) {
        float dx          = float(x - lastX);
        float dy          = float(y - lastY);

        if (dragging && panning) {
            // pan: Shift + Izq o Mid boton
            // desactiva panning para centrar en el origen
        }
        else if (dragging && !panning) {
            // orbitar: Izq boton
            azimuth   += dx * orbitSpeed;
            elevation -= dy * orbitSpeed;
            elevation  = clamp(elevation, 0.01f, float(M_PI) - 0.01f);
        }
        
        lastX = x;
        lastY = y;
        update();
    }

    void processMouseButton(int button, int action, int mods, GLFWwindow* win) {
        if (button == GLFW_MOUSE_BUTTON_LEFT||button == GLFW_MOUSE_BUTTON_MIDDLE) {
            if (action == GLFW_PRESS) {
                dragging  = true;
                panning   = false;
                glfwGetCursorPos(win, &lastX, &lastY);
            } else if (action == GLFW_RELEASE) {
                dragging  = false;
                panning   = false;
            }
        }
        if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            if (action == GLFW_PRESS) {
                Gravity   = true;
            } else if (action == GLFW_RELEASE) {
                Gravity   = false;
            }
        }
    }

    void processScroll(double xoffset, double yoffset) {
        radius -= yoffset * zoomSpeed;
        radius  = clamp(radius, minradius, maxradius);
        update();
    }

    void processKey(int key, int scancode, int action, int mods) {
        if (action == GLFW_PRESS && GLFW_KEY_G) {
            Gravity = !Gravity; // alternar encendido y apagado de la gravedad
            cout << "Gravity: " << (Gravity ? "ON" : "OFF") << endl;
        }
    }
};
Camera camera;

struct BlackHole {
    vec3 position;
    double mass;
    double radius;
    double r_s; // radio de Schwarzschild
    
    BlackHole(vec3 pos, float m) : position(pos), mass(m) {r_s = 2.0 * G * mass / (c * c);}
    bool intercept(float px, float py, float pz)const {
        double dx = double(px) - double(position.x);
        double dy = double(py) - double(position.y);
        double dz = double(pz) - double(position.z);
        double dist2 = dx * dx + dy * dy + dz * dz;
        return dist2 < r_s * r_s;
    } 
};

BlackHole SagA(vec3(0.0f, 0.0f, 0.0f), 8.54e36); // Agujero negro SagitarioA
struct ObjectData {
    vec4 posRadius; // xyz = posicion, w = radio
    vec4 color; // rgb = color, a = sin uso
    float mass;
    vec3 velocity = vec3(0.0f,0.0f,0.0f); //velocidad inicial
};
vector<ObjectData> objects = {
    {vec4(4e11f,0.0f,0.0f,4e10f), vec4(1,1,0,1), 1.98892e30     },
    {vec4(0.0f,0.0f,4e11f,4e10f), vec4(1,0,0,1), 1.98892e30     },
    {vec4(0.0f,0.0f,0.0f, SagA.r_s), vec4(0,0,0,1), SagA.mass   },
    //{ vec4(6e10f, 0.0f, 0.0f, 5e10f), vec4(0,1,0,1) }
};

struct Engine {
    GLuint gridShaderProgram;
    // -- Quad & texture render -- //
    GLFWwindow * window:
    GLuint quadVAO;
    GLuint texture;
    GLuint shaderProgram;
    GLuint computerProgram = 0;
    // -- UBOs -- //
    GLuint cameraUBO = 0;
    GLuint diskUBO = 0;
    GLuint objectUBO = 0;
    
    // -- grid mess vars -- //
    GLuint gridVAO = 0;
    GLuint gridVBO = 0;
    GLuint gridEBO = 0:
    int gridIndexCount = 0;

    int WIDTH = 800;
    int HEIGHT = 600;
    int COMPUTE_WIDTH = 200;
    int COMPUTE_HEIGHT = 150;
    float width = 100000000000.0f; // Width of the viewport in meters
    float height = 75000000000.0f;

    Engine() {
        if (!glfwInit()) {
            cerr << "Failed to initialize GLFW";
            exit(EXIT_FAILURE);
        }
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        window = glfwCreateWindow(WIDTH, HEIGHT, "Black Hole", nullptr, nullptr);
        if (!window) {
            cerr << "Failed to create GLFW window";
            glfwTerminate();
            exit(EXIT_FAILURE);
        }
        glfwMakeContextCurrent(window);
        glewExperimental = GL_TRUE;
        GLenum glewErr = glewInit();
        if (glewErr != GLEW_OK) {
            cerr << "Failed to initialize GLEW: " 
                << (const char*)glewGetErrorString(glewErr)
                << "\n";
            glfwTerminate();
            exit(EXIT_FAILURE);
        }
        cout << "OpenGL version: " 
             << glGetString(GL_VERSION) << "\n";
            this->shaderProgram = CreateShaderProgram();
            gridShaderProgram = CreateGridShaderProgram("grid.vert", "grid.frag");

            computeProgram = CreateComputeShaderProgram("geodesic.comp");
            glGenBuffers(1, &cameraUBO);
            glBindBuffer(GL_UNIFORM_BUFFER, cameraUBO);
            glBufferData(GL_UNIFORM_BUFFER, 128, nullptr, GL_DYNAMIC_DRAW); // alloc ~128 bytes
            glBindBufferBase(GL_UNIFORM_BUFFER, 1, diskUBO); // binding = 2 match shader computacional

            glGenBuffers(1, &diskUBO);
            glBindBuffer(GL_UNIFORM_BUFFER, diskUBO);
            glBufferData(GL_UNIFORM_BUFFER, sizeof(float) * 4, nullptr, GL_DYNAMIC_DRAW); // 3 valores + 1 radio
            glBindBufferBase(GL_UNIFORM_BUFFER, 2, diskUBO); // binding = 3 match shader computacional

            glGenBuffers(1, &objectUBO);
            glBindBuffer(GL_UNIFORM_BUFFER, objectUBO); 
            GLsizeiptr objUBOSize = sizeof(int) + 3 * sizeof(float);
            + 16 * (sizeof(vec4) + sizeof(vec4)) + 16 * sizeof(float);
            glBufferData(GL_UNIFORM_BUFFER, objUBOSize, nullptr, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_UNIFORM_BUFFER, 3, objectUBO); // binding

            auto result = QuadVAO();
            this->quadVAO = result[0];
            this->texture = result[1];
    }

    void generateGrid(const vector<ObjectData>& objects) {
        const int gridSize = 25;
        const float spacing = 1e110f;

        vector<vec3> vertices;
        vector<GLuint> indices;

        for (int z = 0; z <= gridSize; ++z) {
            for (int x = 0; x <= gridSize; ++x) {
                float worldX = (x - gridSize / 2) * spacing;
                float worldZ = (z - gridSize / 2) * spacing;

                float y = 0.0f;

                // ✅ transformar el espacio con geometria de Schawrzschild
                for (const auto& obj : objects) {
                    vec3 objPos = vec3(obj.posRadius);
                    double mass = obj.mass;
                    double radius = obj.posRadius.w;

                    double r_s = 2.0 * G * mass / (c * c);
                    double dx = worldX - objPos.x;
                    double dz = worldZ - objPos.z;
                    double dist = sqrt(dx * dx + dz * dz);

                    // preveer raiz cuadrada negativa en el agujero negro
                    if (dist > r_s) {
                        double deltaY = 2.0 * sqrt(r_s * (dist - r_s));
                        y += static_cast<float>(deltaY) - 3e10f;
                    } else {
                        // 🔴 para puntos dentro o en r_s: marcar fuertemente
                        y += 2.0f * static_cast<float>(sqrt(r_s * r_s)) - 3e10f;  // o agregar valle profundo
                    }
                }

                vertices.emplace_back(worldX, y, worldZ);
            }
    
        // agregar indices para render de GL_LINE 
        for (int z = 0; z < gridSize; ++z) {
            for (int x = 0; x < gridSize; ++x) {
                int i = z * (gridSize + 1) + x;
                indices.push_back(i);
                indices.push_back(i + 1);

                indices.push_back(i);
                indices.push_back(i + gridSize + 1);
            }
        }
    
        //cargar a GPU 
        if (gridVAO == 0) {glGenVertexArrays(1, &gridVAO);}
        if (gridVBO == 0) {glGenBuffers(1, &gridVBO);}
        if (gridEBO == 0) {glGenBuffers(1, &gridEBO);}

        glBindVertexArray(gridVAO);

        glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(vec3), vertices.data(), GL_DINAMIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gridEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0); // posición 0
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(vec3), (void*)0);

        gridIndexCount = indices.size();

        glBindVertexArray(0);
        }
    }

    void drawGrid(const mat4& viewProj) {
        glUseProgram(gridShaderProgram);
        glUniforMatrix4fv(glGetUniformLocation(gridShaderProgram, "viewProj"), 1, GL_FALSE, glm:value_ptr(viewProj));
        glBindVertexArray(gridVAO);

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glDrawElements(GL_LINES, gridIndexCount, GL_UNSIGNED_INT, 0);

        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
    }

    void drawFullScreenQuad() {
        glUseProgram(shaderProgram); //fragmento + shader de vertice
        glBindVertexArray(quadVAO);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1i(glGetUniformLocation(shaderProgram, "screenTexture"), 0);

        dlDisable(GL_DEPTH_TEST);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glEnable(GL_DEPTH_TEST);
    }

    GLuint CreateShaderProgram() {
        const char* vertexShaderSource = R"(
            #version 330 core
            layout(location = 0) in vec3 position;
            layout(location = 1) in vec2 texCoords;
            out vec2 TexCoords;
            void main() {
                gl_Position = vec4(aPos, 0.0, 1.0); // Explicit z = 0
                TexCoord = aTexCoord;
            }
        )";

        const char* fragmentShaderSource = R"(
            #version 330 core
            in vec2 TexCoords
            out vec4 FragColor;
            uniform sampler2D screenTexture;
            void main() {
                FragColor = texture(screenTexture, TexCoord);
            })";
        
        GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertexShader, 1, &vertexShaderSource, nullptr);
        glCompileShader(vertexShader);

        //fragment shader
        GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragmentShader, 1, &fragmentShaderSource, nullptr);
        glCompileShader(fragmentShader);

        // shader program
        GLuint shaderProgram = glCreateProgram();
        glAttachShader(shaderProgram, vertexShader);
        glAttachShader(shaderProgram, fragmentShader);
        glLinkProgram(shaderProgram);

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        return shaderProgram;
    };

    GLuint CreateGridShaderProgram(const char* vertexPath, const char* fragmentPath) {
        auto loadShader = [](const char* path, GLenum type) -> GLuint {
            std::ifstream in(path);
            if (!in.is_open()) {
                std::cerr << "Failed to open shader file: " << path << "\n";
                exit(EXIT_FAILURE);
            }
            std::stringstream ss;
            ss << in.rdbuf();
            std::string srcStr = ss.str();
            const char* src = srcStr.c_str();
            
            GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &src, nullptr);
            glCompileShader(shader);
            GLint success;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success) {
                GLint logLen;
                glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
                std::vector<char> log(logLen);
                glGetShaderInfoLog(shader, logLen, nullptr, log.data());
                std::cerr << "Shader compilation failed: " << log.data() << "\n";
                exit(EXIT_FAILURE);
            }
            return shader;
        };

        GLuint vertexShader = loadShader(vertexPath, GL_VERTEX_SHADER);
        GLuint fragmentShader = loadShader(fragmentPath, GL_FRAGMENT_SHADER);

        GLuint program = glCreateProgram();
        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        glLinkProgram(program);

        GLint linkSuccess;
        glGetProgramiv(program, GL_LINK_STATUS, &linkSuccess);
        if (!linkSuccess) {
            GLint logLen;
            glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLen);
            std::vector<char> log(logLen);
            glGetProgramInfoLog(program, logLen, nullptr, log.data());
            std::cerr << "Program linking failed: " << log.data() << "\n";
            exit(EXIT_FAILURE);
        }

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        return program;
    };

    GLuint CreateComputeShaderProgram(const char* Path) {
        std::ifstream in(Path);
        if (!in.is_open()) {
            std::cerr << "Failed to open compute shader: " << Path << "\n";
            exit(EXIT_FAILURE);
        }
        std::stringstream ss;
        ss << in.rdbuf();
        std::string srcStr = ss.str();
        const char* src = srcStr.c_str();

        //2 Compilar 
        GLuint computeShader = glCreateShader(GL_COMPUTE_SHADER);
        glShaderSource(computeShader, 1, &src, nullptr);
        glCompileShader(computeShader);
        GLint ok;
        glGetShaderiv(computeShader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            GLint logLen;
            glGetShaderiv(computeShader, GL_INFO_LOG_LENGTH, &logLen);
            std::vector<char> log(logLen);
            glGetShaderInfoLog(computeShader, logLen, nullptr, log.data());
            std::cerr << "Compute shader compilation failed: " << log.data() << "\n";
            exit(EXIT_FAILURE);
        }

        //3 Linkear el shader de computo
        GLuint prog = glCreateProgram();
        glAttachShader(prog, computeShader);
        glLinkProgram(prog);
        glGetProgramiv(prog, GL_LINK_STATUS, &linkSuccess);
        if (!ok) {
            GLint logLen;
            glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &logLen);
            std::vector<char> log(logLen);
            glGetProgramInfoLog(prog, logLen, nullptr, log.data());
            std::cerr << "Compute shader program linking failed: " << log.data() << "\n";
            exit(EXIT_FAILURE);
        }

        glDeleteShader(computeShader);
        return prog;
    }

    void dispatchCompute(const camera&cam) {
        int cw = cam.moving ? COMPUTE_WIDTH : 200;
        int ch = cam.moving ? COMPUTE_HEIGHT : 150;

        // 1) realocar la textura si es necesario
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 
                     0, 
                     GL_RGBA32F,
                     cw,
                     ch,
                     0,
                     GL_RGBA,
                     GL_FLOAT,
                     nullptr);
        // 2) bindear el shader de computo con UBOs
        glUseProgram(computeProgram);
        uploadCameraUBO(cam);
        uploadDiskUBO();
        uploadObjectUBO(objects);

        // 3) bindearlo como imagen de unidad 0
        glBindImageTexture(0, texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);

        // 4) despachar grilla
        GLuint groupsX = (GLuint)std::ceil(cw / 16.0f);
        GLuint groupsY = (GLuint)std::ceil(ch / 16.0f);
        glDispatchCompute(groupsX, groupsY, 1);

        // 5) sincronizar
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    }

    void uploadCameraUBO(const Camera& cam) {
        struct UBOData {
            vec3 pos; float _pad0;
            vec3 right; float _pad1;
            vec3 up; float _pad2;
            vec3 forward; float _pad3;
            float tanHalfFov;
            float aspect;
            bool moving;
            int _pad4;
        }data;
        vec3 fwd = normalize(cam.target - cam.position());
        vec3 up = vec3(0, 1, 0); // eje y es para arriba, entonces disco es en el plano x-z
        vec3 right = normalize(cross(fwd, up));
        up = cross(right, fwd);
        
        data.pos = cam.position();
        data.right = right;
        data.up = up;
        data.forward = fwd;
        data.tanHalfFov = tan(radians(60.0f) / 0.5f);
        data.aspect = float(WIDTH) / float(HEIGHT);
        data.moving = cam.dragging || cam.panning;

        glBindBuffer(GL_UNIFORM_BUFFER, cameraUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(UBOData), &data);
    }

    void uploadObjectsUBO(const vector<ObjectData>& objs) {
        struct UBOData {
            int numObjects;
            float _pad0, _pad1, _pad2;
            vec4 positions[16]; // xyz = pos, w = radio
            vec4 colors[16];
            float masses[16];
        }data;
            
        size_t count = std::min(objs.size(), size_t(16));
        data.numObjects = static_cast<int>(count);

        for (size_t i = 0; i < count; ++i) {
            data.positions[i] = objs[i].posRadius;
            data.colors[i] = objs[i].color;
            data.masses[i] = objs[i].mass;
        }

        // cargar
        glBindBuffer(GL_UNIFORM_BUFFER, objectUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(data), &data);
    }

    void uploadDiskUBO() {
        float r1 = SagA.r_s * 2.2f;
        float r2 = SagA.r_s * 5.2f;
        float num = 2.0;
        float thickness = 1e9f;
        float diskData[4] = {r1, r2, num, thickness};

        glBindBuffer(GL_UNIFORM_BUFFER, diskUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(diskData), diskData);
    }

    vector<GLuint> QuadVAO() {
        float quadVertices[] = {
            -1.0f,  1.0f,  0.0f, 1.0f,  // arriba izq
            -1.0f, -1.0f,  0.0f, 0.0f,  // fondo izq
            1.0f, -1.0f,  1.0f, 0.0f,  // fondo der

            -1.0f,  1.0f,  0.0f, 1.0f,  // arriba izq
            1.0f, -1.0f,  1.0f, 0.0f,  // fondo der
            1.0f,  1.0f,  1.0f, 1.0f   // tope der
        };

        GLuint VAO, VBO;
        glGenVertexArrays(1,&VAO);
        glGenBuffers(1,&VBO);

        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttributePointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glEnableVertexAttribArray(1);

        GLuint texture;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, COMPUTE_WIDTH, COMPUTE_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        vector<GLuint> VAOtexture = {VAO, texture};
        return VAOtexture;
    }

    void renderScene() {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(shaderProgram);
        glBindVertexArray(quadVAO);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glfwSwapBuffers(window);
        glfwPollEvents();
    };
};
Engine engine;

void setupCameraCallbacks(GLFWwindow* window) {
    glfwSetWindowUserPointer(window, &camera);

    glfwSetMouseButtonCallback(window, [](GLFWwindow* win, int button, int action, int mods) {
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        cam->processMouseButton(button, action, mods, win);
    });

    glfwSetCursorPosCallback(window, [](GLFWwindow* win, double x, double y) {
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        cam->processMouseMove(x, y);
    });

    glfwSetScrollCallback(window, [](GLFWwindow* win, double xoffset, double yoffset) {
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        cam->processScroll(xoffset, yoffset);
    });

    glfwSetKeyCallback(window, [](GLFWwindow* win, int key, int scancode, int action, int mods) {
        Camera* cam = (Camera*)glfwGetWindowUserPointer(win);
        cam->processKey(key, scancode, action, mods);
    });
}
// ----------------- MAIN ----------------- //
int main() {
    setupCameraCallbacks(engine.window);
    vector<unsigned char> pixels(engine.WIDTH * engine.HEIGHT * 3);

    auto t0 = Clock::now();
    lastPrintTime = chrono::duration<double>(t0.time_since_epoch()).count();

    double lastTime = glfwGetTime();
    int   renderW  = 800, renderH = 600, numSteps = 80000;
    while (!glfwWindowShouldClose(engine.window)) {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);  // La documentacion decia que era buena practica pero opcional
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        double now   = glfwGetTime();
        double dt    = now - lastTime;   // segundo desde ultimo frame
        lastTime     = now;

        // Gravedad
        for (auto& obj : objects) {
            for (auto& obj2 : objects) {
                if (&obj == &obj2) continue; // saltear si es el mismo objeto
                 float dx  = obj2.posRadius.x - obj.posRadius.x;
                 float dy = obj2.posRadius.y - obj.posRadius.y;
                 float dz = obj2.posRadius.z - obj.posRadius.z;
                 float distance = sqrt(dx * dx + dy * dy + dz * dz);
                 if (distance > 0) {
                        vector<double> direction = {dx / distance, dy / distance, dz / distance};
                        //distance *= 1000;
                        double Gforce = (G * obj.mass * obj2.mass) / (distance * distance);

                        double acc1 = Gforce / obj.mass;
                        std::vector<double> acc = {direction[0] * acc1, direction[1] * acc1, direction[2] * acc1};
                        if (Gravity) {
                            obj.velocity.x += acc[0];
                            obj.velocity.y += acc[1];
                            obj.velocity.z += acc[2];

                            obj.posRadius.x += obj.velocity.x;
                            obj.posRadius.y += obj.velocity.y;
                            obj.posRadius.z += obj.velocity.z;
                            cout << "velocity: " <<obj.velocity.x<<", " <<obj.velocity.y<<", " <<obj.velocity.z<<endl;
                        }
                    }
            }
        }



        // ---------- GRILLA ------------- //
        // 2) reconstruir la grilla en CPU
        engine.generateGrid(objects);
        // 5) Sobreponer sobre grilla
        mat4 view = lookAt(camera.position(), camera.target, vec3(0,1,0));
        mat4 proj = perspective(radians(60.0f), float(engine.COMPUTE_WIDTH)/engine.COMPUTE_HEIGHT, 1e9f, 1e14f);
        mat4 viewProj = proj * view;
        engine.drawGrid(viewProj);

        // ---------- RAYTRACER ------------- //
        glViewport(0, 0, engine.WIDTH, engine.HEIGHT);
        engine.dispatchCompute(camera);
        engine.drawFullScreenQuad();

        // 6) presentar en pantalla 
        glfwSwapBuffers(engine.window);
        glfwPollEvents();
    }

    glfwDestroyWindow(engine.window);
    glfwTerminate();
    return 0;
}
   


