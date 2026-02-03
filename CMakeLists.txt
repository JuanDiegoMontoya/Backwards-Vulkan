cmake_minimum_required(VERSION 3.25)

project(BackwardsVulkan)

find_package(Vulkan REQUIRED COMPONENTS shaderc_combined)

add_executable(CoolVulkanApp
	"src/main.cpp"
)

target_compile_features(CoolVulkanApp PUBLIC cxx_std_23)

target_compile_options(CoolVulkanApp
	PUBLIC
	$<$<OR:$<CXX_COMPILER_ID:AppleClang>,$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
		-Wall
		-Wextra
		-Werror
	>
	$<$<CXX_COMPILER_ID:MSVC>:
		/W4
		/WX
		/permissive-
		/Zc:preprocessor # Enable preprocessor compliance
		#/fsanitize=address
	>
)

target_compile_definitions(CoolVulkanApp PUBLIC
	VMA_VULKAN_VERSION=1003000 # Allow VMA to use Vulkan 1.2 and 1.3 features (BDA and maintenance4)
)

target_include_directories(CoolVulkanApp
	PUBLIC
	${Vulkan_INCLUDE_DIRS}
	src
	external
)

target_link_libraries(CoolVulkanApp
	PRIVATE
	Vulkan::Vulkan
	Vulkan::shaderc_combined
)