# Function to read version from VERSION file
function(get_extension_version VERSION_VAR)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VERSION_CONTENTS)
    string(STRIP "${VERSION_CONTENTS}" VERSION_CONTENTS)
    set(${VERSION_VAR} "${VERSION_CONTENTS}" PARENT_SCOPE)
endfunction()