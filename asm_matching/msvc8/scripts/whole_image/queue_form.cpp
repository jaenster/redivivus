// Second, shorter wait-in-line text box between the active text box and
// button in D2Multi's 1.14d form table. Neither the game nor the oracle
// has to reference this unused entry for the linker to retain its data.
#include "Source/D2Multi/Src/ChatDlg.h"
#include "Source/D2Multi/Src/ChatDlg.data.h"

extern "C" {
FORMS_PredefinedFormStrc WaitInLineTextBox = {
    FORM_TextBox, {427, 243, 300, 70}, 0, 0, NULL, NULL, NULL,
    D2Multi::OOGUtilities::gaMultiFormFontParamsFont1, 0
};
}
