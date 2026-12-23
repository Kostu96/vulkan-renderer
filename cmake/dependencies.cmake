include(FetchContent)

if(NOT TARGET glm::glm)
    FetchContent_Declare(
        glm
        EXCLUDE_FROM_ALL
        GIT_REPOSITORY "https://github.com/g-truc/glm.git"
        GIT_TAG "1.0.3"
    )
    FetchContent_MakeAvailable(glm)
endif()
