// The few calls of the PC's window library that the wander sample makes, for a
// console that has no windows, keys or mouse: samples/wander/ps3.cpp.
#pragma once

struct GLFWwindow;
enum {
  GLFW_PRESS = 1, GLFW_CURSOR = 1, GLFW_CURSOR_DISABLED = 1, GLFW_KEY_SPACE = 32, GLFW_KEY_T = 84,
  GLFW_KEY_F1 = 290, GLFW_KEY_F2, GLFW_KEY_F3, GLFW_KEY_F4, GLFW_KEY_LEFT_SHIFT = 340
};
double glfwGetTime();
int glfwGetKey(GLFWwindow*, int key);
void glfwSetInputMode(GLFWwindow*, int mode, int value);
void glfwGetCursorPos(GLFWwindow*, double* x, double* y);
void glfwGetFramebufferSize(GLFWwindow*, int* w, int* h);
void glfwSetWindowTitle(GLFWwindow*, const char* title);
void glfwSetWindowShouldClose(GLFWwindow*, int value);
