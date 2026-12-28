#include "vlk/instance.hpp"
#include "vlk/physical_device.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <iterator>
#include <format>
#include <print>
#include <stdexcept>
#include <string>
#include <string.h>
#include <string_view>
#include <utility>

namespace {

std::string_view severity_name(VkDebugUtilsMessageSeverityFlagBitsEXT severity) {
    switch (severity) {
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
        return "Error";
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
        return "Warning";
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
        return "Info";
    default:
        return "Verbose";
    }
}

std::string type_names(VkDebugUtilsMessageTypeFlagsEXT types) {
    constexpr std::array<std::pair<VkDebugUtilsMessageTypeFlagBitsEXT, std::string_view>, 3> names = { {
        { VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT, "General" },
        { VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT, "Validation" },
        { VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT, "Performance" }
    } };

    std::string result;
    for (const auto& [bit, name] : names) {
        if (types & bit) {
            if (!result.empty()) {
                result += '+';
            }
            result += name;
        }
    }

    return result;
}

VKAPI_ATTR VkBool32 VKAPI_CALL
dbg_callback(VkDebugUtilsMessageSeverityFlagBitsEXT message_severity,
             VkDebugUtilsMessageTypeFlagsEXT message_type,
             const VkDebugUtilsMessengerCallbackDataEXT* callback_data,
             void* user_data) {
    std::println(std::cerr, "[VKR][{} | {}]: {}", type_names(message_type), severity_name(message_severity), callback_data->pMessage);
    return VK_FALSE;
}

const VkDebugUtilsMessengerCreateInfoEXT dbg_messenger_create_info = {
    .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
    .messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
    .messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
    .pfnUserCallback = dbg_callback
};

}

namespace vlk {

Instance::Instance(const VkApplicationInfo& app_info,
                   const std::vector<const char*>& extensions,
                   const std::vector<const char*>& layers,
                   const void* next) {
    auto instance_layer_props = get_layer_properties();
    for (auto& layer : layers) {
        if (std::ranges::none_of(instance_layer_props,
            [layer](auto& layer_prop) {
                return strcmp(layer_prop.layerName, layer) == 0; })) {
            throw std::runtime_error(std::format("Required Vulkan layer is not supported: {}.", layer));
        }
    }

    auto instance_extension_props = get_extension_properties();
    for (auto& layer : layers) {
        std::ranges::move(get_extension_properties(layer), std::back_inserter(instance_extension_props));
    }
    for (auto& extension : extensions) {
        if (std::ranges::none_of(instance_extension_props,
            [extension](auto& extension_prop) {
                return strcmp(extension_prop.extensionName, extension) == 0; })) {
            throw std::runtime_error(std::format("Required Vulkan extension is not supported: {}.", extension));
        }
    }

    const bool enable_debug_messenger = std::ranges::any_of(extensions, [](auto& extension) {
        return strcmp(extension, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0;
    });

    // A messenger chained here reports what vkCreateInstance and vkDestroyInstance find, before the
    // messenger object exists and after it is destroyed.
    VkDebugUtilsMessengerCreateInfoEXT chained_messenger_create_info = dbg_messenger_create_info;
    chained_messenger_create_info.pNext = next;
    const VkInstanceCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = enable_debug_messenger ? &chained_messenger_create_info : next,
        .pApplicationInfo = &app_info,
        .enabledLayerCount = static_cast<uint32_t>(layers.size()),
        .ppEnabledLayerNames = layers.data(),
        .enabledExtensionCount = static_cast<uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data()
    };
    VkResult result = vkCreateInstance(&create_info, nullptr, &handle_);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to create Vulkan instance." };
    }
    
    volkLoadInstanceOnly(handle_);

    if (enable_debug_messenger) {
        VkResult result = vkCreateDebugUtilsMessengerEXT(handle_, &dbg_messenger_create_info, nullptr, &dbg_messenger_);
        if (result != VK_SUCCESS) {
            throw std::runtime_error{ "Failed to create debug messenger." };
        }
    }
}

Instance::~Instance() {
    // Without VK_EXT_debug_utils enabled, the loader may leave this function pointer null.
    if (dbg_messenger_ != VK_NULL_HANDLE) {
        vkDestroyDebugUtilsMessengerEXT(handle_, dbg_messenger_, nullptr);
    }
    vkDestroyInstance(handle_, nullptr);
}

std::vector<PhysicalDevice> Instance::get_physical_devices() const {
    uint32_t count = 0;
    VkResult result = vkEnumeratePhysicalDevices(handle_, &count, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to query physical devices count." };
    }

    std::vector<VkPhysicalDevice> vk_handles{ count };
    result = vkEnumeratePhysicalDevices(handle_, &count, vk_handles.data());
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to enumerate physical devices." };
    }

    std::vector<PhysicalDevice> physical_devices;
    physical_devices.reserve(count);
    for (VkPhysicalDevice handle : vk_handles) {
        physical_devices.push_back(PhysicalDevice{ handle });
    }

    return physical_devices;
}

std::vector<VkExtensionProperties> Instance::get_extension_properties(const char* layer_name) {
    uint32_t count = 0;
    VkResult result = vkEnumerateInstanceExtensionProperties(layer_name, &count, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to query instance extention properties count." };
    }

    std::vector<VkExtensionProperties> props{ count };
    result = vkEnumerateInstanceExtensionProperties(layer_name, &count, props.data());
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to enumerate instance extention properties." };
    }

    return props;
}

std::vector<VkLayerProperties> Instance::get_layer_properties() {
    uint32_t count = 0;
    VkResult result = vkEnumerateInstanceLayerProperties(&count, nullptr);
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to query instance layer properties count." };
    }

    std::vector<VkLayerProperties> props{ count };
    result = vkEnumerateInstanceLayerProperties(&count, props.data());
    if (result != VK_SUCCESS) {
        throw std::runtime_error{ "Failed to enumerate instance layer properties." };
    }

    return props;
}

}
