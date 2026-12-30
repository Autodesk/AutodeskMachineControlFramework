/*++

Copyright (C) 2020 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
	* Redistributions of source code must retain the above copyright
	  notice, this list of conditions and the following disclaimer.
	* Redistributions in binary form must reproduce the above copyright
	  notice, this list of conditions and the following disclaimer in the
	  documentation and/or other materials provided with the distribution.
	* Neither the name of the Autodesk Inc. nor the
	  names of its contributors may be used to endorse or promote products
	  derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*/

#define __AMCIMPL_UI_MENUITEM
#define __AMCIMPL_UI_TOOLBARITEM
#define __AMCIMPL_API_CONSTANTS
#define __AMCIMPL_UI_PAGE
#define __AMCIMPL_UI_DIALOG
#define __AMCIMPL_UI_MODULE

#include "amc_ui_handler.hpp"
#include "amc_ui_menuitem.hpp"
#include "amc_ui_toolbaritem.hpp"
#include "amc_ui_page.hpp"
#include "amc_ui_systemstate.hpp"
#include "amc_ui_custompage.hpp"
#include "amc_ui_dialog.hpp"
#include "amc_ui_module.hpp"
#include "amc_ui_module_contentitem_form.hpp"
#include "amc_ui_module_contentitem_parameterlist.hpp"
#include "amc_ui_module_custom.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_ui_expression.hpp"
#include "amc_toolpathhandler.hpp"

#include "amc_ui_module.hpp"
#include "amc_ui_modulefactory.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_jsonwriter.hpp"
#include "amc_ui_module_item.hpp"
#include "amc_logger.hpp"
#include "amc_statesignalhandler.hpp"
#include "amc_userinformation.hpp"
#include "amc_api_auth.hpp"

#include "amc_api_constants.hpp"

#include "libmc_interfaceexception.hpp"
#include "libmc_exceptiontypes.hpp"

#include "libmcenv_uienvironment.hpp"

#include "libmcui_dynamic.hpp"

#include "PugiXML/pugixml.hpp"

#include <sstream>

using namespace AMC;

CUIHandleEventResponse::CUIHandleEventResponse(uint32_t nErrorCode, const std::string& sErrorMessage, const std::vector<PUIClientAction>& clientActions, const std::string& sReturnValueJSON)
    : m_nErrorCode(nErrorCode), m_clientActions (clientActions), m_sErrorMessage (sErrorMessage), m_ReturnValueJSON (sReturnValueJSON)
{

}

uint32_t CUIHandleEventResponse::getErrorCode()
{
    return m_nErrorCode;
}

std::string CUIHandleEventResponse::getErrorMessage()
{
    return m_sErrorMessage;
}

std::vector<PUIClientAction>& CUIHandleEventResponse::getClientActions()
{
    return m_clientActions;
}

std::string CUIHandleEventResponse::getReturnValueJSON()
{
    return m_ReturnValueJSON;
}

bool CUIHandleEventResponse::externalValueNameIsReserved(const std::string& sName)
{
    if (sName == AMC_API_KEY_UI_EVENTACTIONS)
        return true;

    return false;
}



CUIHandler::CUIHandler(LibMCEnv::PWrapper pEnvironmentWrapper, PUISystemState pUISystemState)
    : m_dLogoAspectRatio (1.0), 
    m_bLoginShowAppName (true),
    m_pUISystemState (pUISystemState),
    m_pEnvironmentWrapper (pEnvironmentWrapper)
{

    if (pEnvironmentWrapper.get() == nullptr)
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
    if (pUISystemState.get() == nullptr)
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

    m_pFrontendDefinition = std::make_shared<CUIFrontendDefinition>(m_pUISystemState->getGlobalChronoInstance (), m_pUISystemState->getStateMachineData()->getFrontendChangeCounter());
}

CUIHandler::~CUIHandler()
{

}

std::string CUIHandler::getAppName()
{
    std::lock_guard<std::mutex> lockGuard(m_Mutex);

	return m_sAppName;
}

std::string CUIHandler::getCopyrightString()
{
    std::lock_guard<std::mutex> lockGuard(m_Mutex);

    return m_sCopyrightString;
}

void CUIHandler::addMenuItem_Unsafe(const std::string& sID, const std::string& sIcon, const std::string& sCaption, const std::string& sDescription, const std::string& sTargetPage, const std::string& sEventName, const CUIExpression& visible)
{
    std::lock_guard<std::mutex> lockGuard(m_Mutex);

    PUIPage pPage;
    if (!sTargetPage.empty ())
        pPage = findPage(sTargetPage);
    if (!sEventName.empty())
        ensureUIEventExists(sEventName);

    auto pMenuItem = std::make_shared<CUIMenuItem>(sID, sIcon, sCaption, sDescription, sTargetPage, sEventName);
    pMenuItem->setVisibleExpression(visible);
    m_MenuItems.push_back(pMenuItem);
}

void CUIHandler::addToolbarItem_Unsafe(const std::string& sID, const std::string& sIcon, const std::string& sCaption, const std::string& sTargetPage, const std::string& sEventName, const CUIExpression& visible)
{
    std::lock_guard<std::mutex> lockGuard(m_Mutex);
    
    PUIPage pPage;
    if (!sTargetPage.empty())
        pPage = findPage(sTargetPage);
    if (!sEventName.empty())
        ensureUIEventExists(sEventName);

    auto pToolbarItem = std::make_shared<CUIToolbarItem>(sID, sIcon, sCaption, sTargetPage, sEventName);
    pToolbarItem->setVisibleExpression(visible);
    m_ToolbarItems.push_back(pToolbarItem);
    m_ToolbarItemUUIDMap.insert(std::make_pair (pToolbarItem->getUUID(), pToolbarItem));
}

PUIPage CUIHandler::findPage(const std::string& sName)
{
    PUIPage pResult;

    auto iPageIter = m_Pages.find(sName);
    if (iPageIter != m_Pages.end())
        pResult = iPageIter->second;

    auto iCustomPageIter = m_CustomPages.find(sName);
    if (iCustomPageIter != m_CustomPages.end())
        pResult = iCustomPageIter->second;

    if (pResult.get () == nullptr)
        throw ELibMCCustomException(LIBMC_ERROR_PAGENOTFOUND, sName);

    return pResult;
}

PUIPage CUIHandler::addPage_Unsafe(const std::string& sName, const CUIExpression& icon, const CUIExpression& caption, const CUIExpression& description, const std::string& sShowEvent)
{
    if (sName.empty ())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPAGENAME);

    auto iPageIterator = m_Pages.find(sName);
    if (iPageIterator != m_Pages.end())
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEPAGE, sName);

    auto iCustomPageIterator = m_CustomPages.find(sName);
    if (iCustomPageIterator != m_CustomPages.end())
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEPAGE, sName);

    auto pPage = std::make_shared<CUIPage> (sName, this, icon, caption, description, sShowEvent);
    m_Pages.insert (std::make_pair (sName, pPage));

    return pPage;
}

PUICustomPage CUIHandler::addCustomPage_Unsafe(const std::string& sName, const std::string& sComponentName, const CUIExpression& icon, const CUIExpression& caption, const CUIExpression& description)
{
    if (sName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPAGENAME);

    auto iPageIterator = m_Pages.find(sName);
    if (iPageIterator != m_Pages.end())
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEPAGE, sName);

    auto iCustomPageIterator = m_CustomPages.find(sName);
    if (iCustomPageIterator != m_CustomPages.end())
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEPAGE, sName);

    auto pPage = std::make_shared<CUICustomPage>(sName, sComponentName, this, icon, caption, description);
    m_CustomPages.insert(std::make_pair(sName, pPage));

    return pPage;

}

PUIDialog CUIHandler::addDialog_Unsafe(const std::string& sName, const std::string& sTitle, const CUIExpression& icon, const CUIExpression& caption, const CUIExpression& description, const CUIExpression& active, const CUIExpression& closable)
{
    if (sName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDDIALOGNAME);

    auto iIterator = m_Dialogs.find(sName);
    if (iIterator != m_Dialogs.end())
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEDIALOG, sName);

    auto pDialog = std::make_shared<CUIDialog>(sName, sTitle, this, icon, caption, description, active, closable);
    m_Dialogs.insert(std::make_pair(sName, pDialog));

    return pDialog;

}

PUIDialog CUIHandler::findDialog(const std::string& sName)
{
    auto iter = m_Dialogs.find(sName);

    if (iter == m_Dialogs.end())
        throw ELibMCCustomException(LIBMC_ERROR_DIALOGNOTFOUND, sName);

    return iter->second;

}

void CUIHandler::setCoreResourcePackage(PResourcePackage pCoreResourcePackage)
{
    m_pCoreResourcePackage = pCoreResourcePackage;

}

void CUIHandler::loadSessionVariablesFromXML(pugi::xml_node& sessionVariablesNode)
{
    auto parameterNodes = sessionVariablesNode.children("parameter");
    for (pugi::xml_node parameterNode : parameterNodes) {
        auto nameAttrib = parameterNode.attribute("name");
        if (nameAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGSESSIONVARIABLENAME);
        std::string sName = nameAttrib.as_string();

        auto typeAttrib = parameterNode.attribute("type");
        if (typeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGSESSIONVARIABLETYPE, sName);

        auto descriptionAttrib = parameterNode.attribute("description");
        auto defaultValueAttrib = parameterNode.attribute("default");

        m_pFrontendDefinition->addSessionVariable(sName, typeAttrib.as_string(), descriptionAttrib.as_string(), defaultValueAttrib.as_string());
    }
}

void CUIHandler::validateSessionReferences()
{
    std::vector<std::string> references;

    m_pFrontendDefinition->collectSessionReferences(references);

    for (auto& pPage : m_Pages)
        pPage.second->collectSessionReferences(references);
    for (auto& pCustomPage : m_CustomPages)
        pCustomPage.second->collectSessionReferences(references);
    for (auto& pDialog : m_Dialogs)
        pDialog.second->collectSessionReferences(references);

    for (auto& pMenuItem : m_MenuItems)
        pMenuItem->getVisibleExpression().getSessionReferences(references);
    for (auto& pToolbarItem : m_ToolbarItems)
        pToolbarItem->getVisibleExpression().getSessionReferences(references);

    auto pAccessControl = m_pUISystemState->getAccessControl();
    for (auto& sReference : references)
        CUIFrontendState::validateSessionReference(sReference, m_pFrontendDefinition.get(), pAccessControl.get());
}


void CUIHandler::loadFromXML(pugi::xml_node& xmlNode, const std::string& sUILibraryPath)
{
    auto pStateMachineData = m_pUISystemState->getStateMachineData();
    auto pLogger = m_pUISystemState->getLogger();
    auto pMeshHandler = m_pUISystemState->getMeshHandler();
    auto pToolpathHandler = m_pUISystemState->getToolpathHandler();
    auto pDataSeriesHandler = m_pUISystemState->getDataSeriesHandler();

    if (m_pCoreResourcePackage.get() == nullptr)
        throw ELibMCInterfaceException(LIBMC_ERROR_NOCORERESOURCEPACKAGE);

    m_sAppName = "";
    m_sCopyrightString = "";

    try {
        auto pUIPluginWrapper = LibMCUI::CWrapper::loadLibrary(sUILibraryPath);
        auto pUIEventHandler = pUIPluginWrapper->CreateEventHandler();

        pUIPluginWrapper->InjectComponent ("LibMCEnv", m_pEnvironmentWrapper->GetSymbolLookupMethod ());

        m_pUIPluginWrapper = pUIPluginWrapper;
        m_pUIEventHandler = pUIEventHandler;
    }
    catch (std::exception& E) {
        throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTLOADUILIBRARY, E.what ());
    }

    m_ToolbarItems.clear();
    m_MenuItems.clear();

    auto appnameAttrib = xmlNode.attribute("appname");
    if (appnameAttrib.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGAPPNAME);
    m_sAppName = appnameAttrib.as_string();

    auto copyrightAttrib = xmlNode.attribute("copyright");
    if (copyrightAttrib.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOPYRIGHT);
    m_sCopyrightString = copyrightAttrib.as_string();

    auto mainpageAttrib = xmlNode.attribute("mainpage");
    if (mainpageAttrib.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGMAINPAGE);
    std::string sMainPage(mainpageAttrib.as_string());

    auto defaultThemeAttrib = xmlNode.attribute("defaulttheme");
    m_sDefaultTheme = defaultThemeAttrib.empty() ? "light" : defaultThemeAttrib.as_string();

    auto parseColorBlock = [](pugi::xml_node& parentNode, std::map<std::string, uint32_t>& targetMap)
    {
        auto colorNodes = parentNode.children("color");
        for (pugi::xml_node colorNode : colorNodes) {
            auto nameColorAttrib = colorNode.attribute("name");
            auto redColorAttrib = colorNode.attribute("red");
            auto greenColorAttrib = colorNode.attribute("green");
            auto blueColorAttrib = colorNode.attribute("blue");

            std::string sColorName = nameColorAttrib.as_string();
            if (sColorName.empty ())
                throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOLORNAME);
            if (redColorAttrib.empty())
                throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOLORREDCHANNEL);
            if (greenColorAttrib.empty())
                throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOLORGREENCHANNEL);
            if (blueColorAttrib.empty())
                throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOLORBLUECHANNEL);

            double dRed = redColorAttrib.as_double(-1.0);
            double dGreen = greenColorAttrib.as_double(-1.0);
            double dBlue = blueColorAttrib.as_double(-1.0);
            if ((dRed < 0.0) || (dRed > 1.0))
                throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDCOLORREDCHANNEL);
            if ((dGreen < 0.0) || (dGreen > 1.0))
                throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDCOLORGREENCHANNEL);
            if ((dBlue < 0.0) || (dBlue > 1.0))
                throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDCOLORBLUECHANNEL);

            int32_t nRed = (int32_t)(dRed * 255.0f);
            int32_t nGreen = (int32_t)(dGreen * 255.0f);
            int32_t nBlue = (int32_t)(dBlue * 255.0f);
            if (nRed < 0) nRed = 0;
            if (nGreen < 0) nGreen = 0;
            if (nBlue < 0) nBlue = 0;
            if (nRed > 255) nRed = 255;
            if (nGreen > 255) nGreen = 255;
            if (nBlue > 255) nBlue = 255;

            uint32_t nColor = (nRed + nGreen * 256 + nBlue * 65536);
            targetMap.insert(std::make_pair (sColorName, nColor));
        }
    };

    auto colorsNode = xmlNode.child("colors");
    if (!colorsNode.empty())
        parseColorBlock(colorsNode, m_Colors);

    auto darkColorsNode = xmlNode.child("darkcolors");
    if (!darkColorsNode.empty())
        parseColorBlock(darkColorsNode, m_DarkColors);

    auto loginNode = xmlNode.child("login");
    if (!loginNode.empty()) {
        m_LoginBackgroundUUID = CUIExpression(loginNode, "backgroundresource", "");
        m_DarkLoginBackgroundUUID = CUIExpression(loginNode, "dark_backgroundresource", "");
        m_LoginWelcomeMessage = CUIExpression(loginNode, "welcomemessage", "");

        auto loginStyleAttrib = loginNode.attribute("loginstyle");
        m_sLoginStyle = loginStyleAttrib.empty() ? "classic" : loginStyleAttrib.as_string();

        m_LoginSubtitle = CUIExpression(loginNode, "loginsubtitle", "");

        auto showAppNameAttrib = loginNode.attribute("showappname");
        m_bLoginShowAppName = showAppNameAttrib.empty() ? true : showAppNameAttrib.as_bool();

        auto panelResourceAttrib = loginNode.attribute("panelresource");
        m_sPanelResourceName = panelResourceAttrib.empty() ? "" : panelResourceAttrib.as_string();

        auto darkPanelResourceAttrib = loginNode.attribute("dark_panelresource");
        m_sDarkPanelResourceName = darkPanelResourceAttrib.empty() ? "" : darkPanelResourceAttrib.as_string();
    }


    auto logoNode = xmlNode.child("logo");
    if (!logoNode.empty()) {

        auto resourceAttrib = logoNode.attribute("resource");
        if (resourceAttrib.empty ())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGLOGORESOURCE);

        auto pResourceEntry = m_pCoreResourcePackage->findEntryByName(resourceAttrib.as_string(), true);
        m_sLogoUUID = pResourceEntry->getUUID ();

        auto darkResourceAttrib = logoNode.attribute("dark_resource");
        if (!darkResourceAttrib.empty()) {
            auto pDarkResourceEntry = m_pCoreResourcePackage->findEntryByName(darkResourceAttrib.as_string(), true);
            m_sDarkLogoUUID = pDarkResourceEntry->getUUID();
        }

        auto aspectratioAttrib = logoNode.attribute("aspectratio");
        if (!aspectratioAttrib.empty()) {
            m_dLogoAspectRatio = aspectratioAttrib.as_float();
        }
        else {
            m_dLogoAspectRatio = 1.0;
        }

        if ((m_dLogoAspectRatio < AMC_UI_IMAGE_MINASPECTRATIO) || (m_dLogoAspectRatio > AMC_UI_IMAGE_MAXASPECTRATIO))
            throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDASPECTRATIO, std::to_string(m_dLogoAspectRatio));
    }

    auto sessionVariablesNode = xmlNode.child("sessionvariables");
    if (!sessionVariablesNode.empty())
        loadSessionVariablesFromXML(sessionVariablesNode);

    auto pageNodes = xmlNode.children("page");
    for (pugi::xml_node pageNode : pageNodes) {

        auto pageNameAttrib = pageNode.attribute("name");
        if (pageNameAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGPAGENAME);
        std::string sPageName(pageNameAttrib.as_string());
        
        std::string sShowEvent;
        auto pageShowEventAttrib = pageNode.attribute("showevent");
        if (!pageShowEventAttrib.empty())
            sShowEvent = pageShowEventAttrib.as_string();

        CUIExpression icon(pageNode, "icon");
        CUIExpression caption(pageNode, "caption");
        CUIExpression description(pageNode, "description");

        auto pPage = addPage_Unsafe(sPageName, icon, caption, description, sShowEvent);
        pPage->setVisibleExpression(CUIExpression(pageNode, "visible", "1"));

        auto pageChildren = pageNode.children();
        for (pugi::xml_node pageChild : pageChildren) {
            
            auto pModuleEnvironment = std::make_shared<CUIModuleEnvironment>(m_pUISystemState, pPage.get(), m_pCoreResourcePackage, m_pFrontendDefinition.get ());
            auto pModule = CUIModuleFactory::createModule(pageChild, sPageName, pModuleEnvironment);
            pPage->addModule(pModule);

        }

    }


    auto custompageNodes = xmlNode.children("custompage");
    for (pugi::xml_node custompageNode : custompageNodes) {

        auto pageNameAttrib = custompageNode.attribute("name");
        if (pageNameAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGPAGENAME);
        std::string sPageName(pageNameAttrib.as_string());

        CUIExpression icon(custompageNode, "icon");
        CUIExpression caption(custompageNode, "caption");
        CUIExpression description(custompageNode, "description");

        auto componentNameAttrib = custompageNode.attribute("component");
        if (componentNameAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGCOMPONENTNAME);
        std::string sComponentName(componentNameAttrib.as_string());
        

        auto pPage = addCustomPage_Unsafe(sPageName, sComponentName, icon, caption, description);
        pPage->setVisibleExpression(CUIExpression(custompageNode, "visible", "1"));

        auto pCustomModuleEnvironment = std::make_shared<CUIModuleEnvironment>(m_pUISystemState, pPage.get(), m_pCoreResourcePackage, m_pFrontendDefinition.get ());
        auto pCustomModule = std::make_shared<CUIModule_Custom>(custompageNode, sPageName, pCustomModuleEnvironment);
        pPage->addModule(pCustomModule);

        auto modulesNode = custompageNode.child("modules");
        if (!modulesNode.empty()) {

            auto modulesChildren = modulesNode.children();
            for (pugi::xml_node moduleChild : modulesChildren) {

                auto pModuleEnvironment = std::make_shared<CUIModuleEnvironment>(m_pUISystemState, pPage.get(), m_pCoreResourcePackage, m_pFrontendDefinition.get ());
                auto pModule = CUIModuleFactory::createModule(moduleChild, sPageName, pModuleEnvironment);
                pPage->addModule(pModule);

            }

        }

    }


    auto dialogNodes = xmlNode.children("dialog");
    for (pugi::xml_node dialogNode : dialogNodes) {

        auto dialogNameAttrib = dialogNode.attribute("name");
        if (dialogNameAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGPAGENAME);
        std::string sDialogName(dialogNameAttrib.as_string());

        CUIExpression icon(dialogNode, "icon");
        CUIExpression caption(dialogNode, "caption");
        CUIExpression description(dialogNode, "description");

        auto dialogTitleAttrib = dialogNode.attribute("title");
        std::string sDialogTitle(dialogTitleAttrib.as_string());

        // active: optional, server-driven open state (usually sync:active="machine.group.param").
        // closable: defaults to true; "0" removes every client-side way of closing the dialog.
        CUIExpression active(dialogNode, "active");
        CUIExpression closable(dialogNode, "closable", "1");
        active.checkExpressionSyntax(pStateMachineData);
        closable.checkExpressionSyntax(pStateMachineData);

        auto pDialog = addDialog_Unsafe(sDialogName, sDialogTitle, icon, caption, description, active, closable);
        pDialog->setVisibleExpression(CUIExpression(dialogNode, "visible", "1"));

        auto dialogChildren = dialogNode.children();
        for (pugi::xml_node dialogChild : dialogChildren) {

            auto pModuleEnvironment = std::make_shared<CUIModuleEnvironment>(m_pUISystemState, pDialog.get(), m_pCoreResourcePackage, m_pFrontendDefinition.get ());
            auto pModule = CUIModuleFactory::createModule(dialogChild, sDialogName, pModuleEnvironment);
            pDialog->addModule(pModule);

        }

    }


    auto menuNode = xmlNode.child("menu");
    if (menuNode.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGMENUNODE);

    auto menuLogoResourceAttrib = menuNode.attribute("logoresource");
    m_sMenuLogoResourceName = menuLogoResourceAttrib.as_string();

    auto darkMenuLogoResourceAttrib = menuNode.attribute("dark_logoresource");
    m_sDarkMenuLogoResourceName = darkMenuLogoResourceAttrib.as_string();

    auto menuItems = menuNode.children("item");
    for (pugi::xml_node menuItem : menuItems) {
        auto idAttrib = menuItem.attribute("id");
        if (idAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGMENUITEMID);

        auto iconAttrib = menuItem.attribute("icon");
        if (iconAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGMENUITEMICON);

        auto captionAttrib = menuItem.attribute("caption");
        if (captionAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGMENUITEMCAPTION);

        auto descriptionAttrib = menuItem.attribute("description");

        auto targetPageAttrib = menuItem.attribute("targetpage");
        auto eventNameAttrib = menuItem.attribute("event");

        addMenuItem_Unsafe(idAttrib.as_string(), iconAttrib.as_string(), captionAttrib.as_string(), descriptionAttrib.as_string(), targetPageAttrib.as_string(), eventNameAttrib.as_string (), CUIExpression(menuItem, "visible", "1"));
    }

    auto toolbarNode = xmlNode.child("toolbar");
    if (toolbarNode.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGTOOLBARNODE);

    auto toolbarLogoResourceAttrib = toolbarNode.attribute("logoresource");
    m_ToolbarLogoResourceName = toolbarLogoResourceAttrib.as_string();

    auto darkToolbarLogoResourceAttrib = toolbarNode.attribute("dark_logoresource");
    m_DarkToolbarLogoResourceName = darkToolbarLogoResourceAttrib.as_string();

    auto toolbarItems = toolbarNode.children("item");
    for (pugi::xml_node toolbarItem : toolbarItems) {
        auto idAttrib = toolbarItem.attribute("id");
        if (idAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGTOOLBARITEMID);

        auto iconAttrib = toolbarItem.attribute("icon");
        if (iconAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGTOOLBARITEMICON);

        auto captionAttrib = toolbarItem.attribute("caption");
        if (captionAttrib.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGTOOLBARITEMCAPTION);

        auto targetPageAttrib = toolbarItem.attribute("targetpage");
        auto eventNameAttrib = toolbarItem.attribute("event");

        addToolbarItem_Unsafe(idAttrib.as_string(), iconAttrib.as_string(), captionAttrib.as_string(), targetPageAttrib.as_string(), eventNameAttrib.as_string(), CUIExpression(toolbarItem, "visible", "1"));
    }

    auto pMainPage = findPage (sMainPage);
    m_sMainPageName = pMainPage->getName();

    // Update all cross-references!
    for (auto pPage : m_Pages)
        pPage.second->configurePostLoading();
    for (auto pCustomPage : m_CustomPages)
        pCustomPage.second->configurePostLoading();
    for (auto pDialog : m_Dialogs)
        pDialog.second->configurePostLoading();

    validateSessionReferences();

}

PUIModule CUIHandler::findModule(const std::string& sUUID)
{
    for (auto pPage : m_Pages) {
        auto pModuleItem = pPage.second->findModuleByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    for (auto pCustomPage : m_CustomPages) {
        auto pModuleItem = pCustomPage.second->findModuleByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    for (auto pDialog : m_Dialogs) {
        auto pModuleItem = pDialog.second->findModuleByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    return nullptr;
}

PUIPage CUIHandler::findPageByUUID(const std::string& sUUID)
{
    for (auto pPage : m_Pages) {
        if (pPage.second->getUUID() == sUUID)
            return pPage.second;
    }

    for (auto pCustomPage : m_CustomPages) {
        if (pCustomPage.second->getUUID() == sUUID)
            return pCustomPage.second;
    }

    return nullptr;
}
template <class C> std::shared_ptr<C> mapInternalUIEnvInstance(std::shared_ptr<LibMCEnv::Impl::IBase> pImplInstance, LibMCEnv::PWrapper pWrapper)
{
    if (pWrapper.get() == nullptr)
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

    auto pExternalInstance = std::make_shared <C>(pWrapper.get(), (LibMCEnv::Impl::IBase*)(pImplInstance.get()));
    pImplInstance->IncRefCount();
    return pExternalInstance;
}


void CUIHandler::ensureUIEventExists(const std::string& sEventName)
{
    if (!m_pUIEventHandler)
        throw ELibMCCustomException(LIBMC_ERROR_EVENTNOTFOUND, sEventName);

    std::string sSenderUUID = AMCCommon::CUtils::createUUID();
    std::string sDummySessionUUID = AMCCommon::CUtils::createUUID();
    std::string sDummySessionKey = AMCCommon::CUtils::calculateRandomSHA256String(1);

    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();
	//auto pDummyFrontendState = std::make_shared<CUIFrontendState>(pGlobalChrono);
    auto pDummyAPIAuth = std::make_shared<CAPIAuth>(sDummySessionUUID, sDummySessionKey, CUserInformation::makeEmpty(), false, nullptr);

    LibMCEnv::Impl::PUIEnvironment pInternalUIEnvironment = std::make_shared<LibMCEnv::Impl::CUIEnvironment>(this, sSenderUUID, "", pDummyAPIAuth, m_pUISystemState->getTestOutputPath());
    auto pExternalEnvironment = mapInternalUIEnvInstance<LibMCEnv::CUIEnvironment>(pInternalUIEnvironment, m_pEnvironmentWrapper);

    // Create event to see if it exists.
    try {
        auto pEvent = m_pUIEventHandler->CreateEvent(sEventName, pExternalEnvironment);
        pEvent = nullptr;
    }
    catch (LibMCUI::ELibMCUIException& E) {
        throw ELibMCCustomException(LIBMC_ERROR_EVENTNOTFOUND, sEventName + "/" + E.what());
    }
    catch (...) {
        throw;
    }

}


CUIHandleEventResponse CUIHandler::handleEvent(const std::string& sEventName, const std::string& sSenderUUID, const std::string& sEventFormPayloadJSON, const std::string& sEventParameterJSON, PAPIAuth pAPIAuth)
{
    auto pLogger = m_pUISystemState->getLogger();

    uint32_t nErrorCode = 0;
    std::string sErrorMessage;

    std::vector<PUIClientAction> clientActions;
    std::string returnValueJSON;

    try {

        std::string sSenderPath;
        AMC::PUIPage pPage;
        if (!sSenderUUID.empty()) {

            auto iToolbarIter = m_ToolbarItemUUIDMap.find(sSenderUUID);
            if (iToolbarIter != m_ToolbarItemUUIDMap.end()) {
                sSenderPath = "toolbar." + iToolbarIter->second->getID();
            }
            else {

				// Try to find the page of the sender
                pPage = findPageByUUID(sSenderUUID);
				if (pPage.get() != nullptr) {
                    // If we have a page, we can use the sender path
                    sSenderPath = pPage->getName();
				}
                else {
					// Try to find the page of the module item
                    pPage = findPageOfModuleItem(sSenderUUID);
                    if (pPage.get() == nullptr)
                        throw ELibMCCustomException(LIBMC_ERROR_COULDNOTFINDEVENTSENDERPAGE, sEventName + "/" + sSenderUUID);

                    auto pModuleItem = pPage->findModuleItemByUUID(sSenderUUID);
                    if (pModuleItem.get() == nullptr)
                        throw ELibMCCustomException(LIBMC_ERROR_COULDNOTFINDEVENTSENDER, sEventName + "/" + sSenderUUID);

                    sSenderPath = pModuleItem->findElementPathByUUID(sSenderUUID);
                    if (sSenderPath.empty())
                        sSenderPath = pModuleItem->getItemPath();
                }

            }

        }

        LibMCEnv::Impl::PUIEnvironment pInternalUIEnvironment = std::make_shared<LibMCEnv::Impl::CUIEnvironment>(this, sSenderUUID, sSenderPath, pAPIAuth, m_pUISystemState->getTestOutputPath());
        auto pExternalEnvironment = mapInternalUIEnvInstance<LibMCEnv::CUIEnvironment>(pInternalUIEnvironment, m_pEnvironmentWrapper);

        auto pEvent = m_pUIEventHandler->CreateEvent(sEventName, pExternalEnvironment);
        pInternalUIEnvironment->setExternalEventParameters(sEventParameterJSON);

        /*if (!sEventParameterJSON.empty()) {
            rapidjson::Document document;
            document.Parse(sEventParameterJSON.c_str());
            if (!document.IsObject())
                throw ELibMCCustomException(LIBMC_ERROR_COULDNOTPARSEEVENTPARAMETERS, sEventName);

            for (rapidjson::Value::ConstMemberIterator itr = document.MemberBegin();
                itr != document.MemberEnd(); ++itr)
            {
                if (!itr->name.IsString())
                    throw ELibMCCustomException(LIBMC_ERROR_INVALIDEVENTPARAMETERS, sEventName);

                std::string sPayloadName = itr->name.GetString();
                if (!sPayloadName.empty()) {

                    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString (sPayloadName))
                        throw ELibMCCustomException(LIBMC_ERROR_INVALIDEVENTPARAMETERNAME, sPayloadName);

                    if (itr->value.IsString()) {
                        std::string sPayloadValue = itr->value.GetString();
                        pInternalUIEnvironment->addExternalEventParameter (sPayloadName, sPayloadValue);
                    }

                    if (itr->value.IsBool()) {
                        std::string sPayloadValue = itr->value.GetBool() ? "1" : "0";
                        pInternalUIEnvironment->addExternalEventParameter(sPayloadName, sPayloadValue);
                    }

                    if (itr->value.IsInt()) {
                        std::string sPayloadValue = std::to_string (itr->value.GetInt64());
                        pInternalUIEnvironment->addExternalEventParameter(sPayloadName, sPayloadValue);
                    }

                    if (itr->value.IsDouble()) {
                        std::string sPayloadValue = std::to_string(itr->value.GetDouble());
                        pInternalUIEnvironment->addExternalEventParameter(sPayloadName, sPayloadValue);
                    }
                }

            }

        } */

        auto pClientVariableHandler = pAPIAuth->getLegacyParameterHandler(true);
        if ((pClientVariableHandler != nullptr) && (!sEventFormPayloadJSON.empty())) {

            rapidjson::Document document;
            document.Parse(sEventFormPayloadJSON.c_str());
            if (!document.IsObject())
                throw ELibMCCustomException(LIBMC_ERROR_COULDNOTPARSEEVENTPARAMETERS, sEventName);

            // Decode the entire form before changing any client variables.
            std::vector<std::pair<std::string, std::string>> fields;
            fields.reserve(document.MemberCount());
            for (rapidjson::Value::ConstMemberIterator itr = document.MemberBegin();
                itr != document.MemberEnd(); ++itr)
            {
                if (!itr->name.IsString())
                    throw ELibMCCustomException(LIBMC_ERROR_INVALIDEVENTPARAMETERS, sEventName);
                std::string sPayloadValue;

                if (itr->value.IsString()) {
                    sPayloadValue = itr->value.GetString();
                }
                else if (itr->value.IsInt64()) {
                    sPayloadValue = std::to_string(itr->value.GetInt64());
                }
                else if (itr->value.IsBool()) {
                    sPayloadValue = std::to_string(itr->value.GetBool());
                }
                else if (itr->value.IsDouble()) {
                    sPayloadValue = std::to_string(itr->value.GetDouble());
                }
                else
                    throw ELibMCCustomException(LIBMC_ERROR_INVALIDEVENTPARAMETERS, sEventName);

                fields.emplace_back(itr->name.GetString(), std::move(sPayloadValue));
            }

            for (const auto& field : fields) {
                const auto& sEntityUUID = field.first;
                const auto& sPayloadValue = field.second;
                if (pPage.get() != nullptr) {
                    auto pModuleItem = pPage->findModuleItemByUUID(sEntityUUID);
                    if (pModuleItem.get() != nullptr) {
                        pModuleItem->setEventPayloadValue(sEventName, sEntityUUID, sPayloadValue, pClientVariableHandler);

                        // A content poll may resync the client variable before the handler reads it.
                        if (std::dynamic_pointer_cast<CUIModule_ContentForm>(pModuleItem).get() != nullptr) {
                            std::string sEntityPath = pModuleItem->findElementPathByUUID(sEntityUUID);
                            pInternalUIEnvironment->capturePostedFormValue(sEntityPath, pClientVariableHandler->findGroup(sEntityPath, true), sPayloadValue);
                        }
                    }
                }
            }

        }

        pEvent->Handle(pExternalEnvironment);

        clientActions = pInternalUIEnvironment->getClientActions();

        returnValueJSON = pInternalUIEnvironment->getExternalEventReturnValues();

    }
    catch (LibMCUI::ELibMCUIException& UIException) {
        nErrorCode = UIException.getErrorCode();
        sErrorMessage = UIException.what();
    }
    catch (ELibMCInterfaceException& Exception) {
        nErrorCode = Exception.getErrorCode();
        sErrorMessage = Exception.what();
    }
    catch (std::exception& StdException) {
        nErrorCode = LIBMC_ERROR_COULDNOTHANDLEEVENT;
        sErrorMessage = StdException.what();
    }


    if (nErrorCode) {
        pLogger->logMessage(sErrorMessage, "ui", AMC::eLogLevel::Message);

    }

    return CUIHandleEventResponse(nErrorCode, sErrorMessage, clientActions, returnValueJSON);


}

AMC::PUISystemState CUIHandler::getUISystemState()
{
    return m_pUISystemState;
}

PResourcePackage CUIHandler::getCoreResourcePackage()
{
    if (m_pCoreResourcePackage.get() == nullptr)
        throw ELibMCInterfaceException(LIBMC_ERROR_NOCORERESOURCEPACKAGE);

    return m_pCoreResourcePackage;

}



/////////////////////////////////////////////////////////////////////////////////////
// Legacy UI System
/////////////////////////////////////////////////////////////////////////////////////

PUIModuleItem CUIHandler::findModuleItem(const std::string& sUUID)
{
    for (auto pPage : m_Pages) {
        auto pModuleItem = pPage.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    for (auto pCustomPage : m_CustomPages) {
        auto pModuleItem = pCustomPage.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    for (auto pDialog : m_Dialogs) {
        auto pModuleItem = pDialog.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pModuleItem;
    }

    return nullptr;
}


PUIPage CUIHandler::findPageOfModuleItem(const std::string& sUUID)
{
    for (auto pPage : m_Pages) {
        auto pModuleItem = pPage.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pPage.second;
    }

    for (auto pCustomPage : m_CustomPages) {
        auto pModuleItem = pCustomPage.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pCustomPage.second;
    }

    for (auto pDialog : m_Dialogs) {
        auto pModuleItem = pDialog.second->findModuleItemByUUID(sUUID);
        if (pModuleItem.get() != nullptr)
            return pDialog.second;
    }

    return nullptr;
}



void CUIHandler::populateClientVariables(CParameterHandler* pClientVariableHandler)
{
    LibMCAssertNotNull(pClientVariableHandler);
    for (auto pPage : m_Pages) {
        pPage.second->populateClientVariables(pClientVariableHandler);
    }

    for (auto pCustomPage : m_CustomPages) {
        pCustomPage.second->populateClientVariables(pClientVariableHandler);
    }

    for (auto pDialog : m_Dialogs) {
        pDialog.second->populateClientVariables(pClientVariableHandler);
    }
}
/////////////////////////////////////////////////////////////////////////////////////
// Shared UI bootstrap configuration
/////////////////////////////////////////////////////////////////////////////////////

void CUIHandler::writeConfigurationToJSON(CJSONWriter& writer)
{
    auto pStateMachineData = m_pUISystemState->getStateMachineData();

    writer.addString(AMC_API_KEY_UI_APPNAME, m_sAppName);
    writer.addString(AMC_API_KEY_UI_COPYRIGHT, m_sCopyrightString);
    writer.addString(AMC_API_KEY_UI_MAINPAGE, m_sMainPageName);

    writer.addString(AMC_API_KEY_UI_LOGOUUID, m_sLogoUUID);
    if (!m_sDarkLogoUUID.empty())
        writer.addString(AMC_API_KEY_UI_DARKLOGOUUID, m_sDarkLogoUUID);
    writer.addDouble(AMC_API_KEY_UI_LOGOASPECTRATIO, m_dLogoAspectRatio);

    if (!m_ToolbarLogoResourceName.empty()) {
        auto pToolbarLogoResource = m_pCoreResourcePackage->findEntryByName(m_ToolbarLogoResourceName, true);
        writer.addString(AMC_API_KEY_UI_TOOLBARLOGOUUID, pToolbarLogoResource->getUUID());
    }
    if (!m_DarkToolbarLogoResourceName.empty()) {
        auto pDarkToolbarLogoResource = m_pCoreResourcePackage->findEntryByName(m_DarkToolbarLogoResourceName, true);
        writer.addString(AMC_API_KEY_UI_DARKTOOLBARLOGOUUID, pDarkToolbarLogoResource->getUUID());
    }

    if (!m_sMenuLogoResourceName.empty()) {
        auto pMenuLogoResource = m_pCoreResourcePackage->findEntryByName(m_sMenuLogoResourceName, true);
        writer.addString(AMC_API_KEY_UI_MENULOGOUUID, pMenuLogoResource->getUUID());
    }
    if (!m_sDarkMenuLogoResourceName.empty()) {
        auto pDarkMenuLogoResource = m_pCoreResourcePackage->findEntryByName(m_sDarkMenuLogoResourceName, true);
        writer.addString(AMC_API_KEY_UI_DARKMENULOGOUUID, pDarkMenuLogoResource->getUUID());
    }

    if (!m_LoginBackgroundUUID.isEmpty(pStateMachineData)) {
        auto pResourceEntry = m_pCoreResourcePackage->findEntryByName(m_LoginBackgroundUUID.evaluateStringValue(pStateMachineData), true);
        writer.addString(AMC_API_KEY_UI_LOGINBACKGROUNDUUID, pResourceEntry->getUUID());
    }
    if (!m_DarkLoginBackgroundUUID.isEmpty(pStateMachineData)) {
        auto pDarkResourceEntry = m_pCoreResourcePackage->findEntryByName(m_DarkLoginBackgroundUUID.evaluateStringValue(pStateMachineData), true);
        writer.addString(AMC_API_KEY_UI_DARKLOGINBACKGROUNDUUID, pDarkResourceEntry->getUUID());
    }
    writer.addString(AMC_API_KEY_UI_LOGINWELCOMEMESSAGE, m_LoginWelcomeMessage.evaluateStringValue(pStateMachineData));

    writer.addString(AMC_API_KEY_UI_LOGINSTYLE, m_sLoginStyle);
    writer.addString(AMC_API_KEY_UI_LOGINSUBTITLE, m_LoginSubtitle.evaluateStringValue(pStateMachineData));
    writer.addBoolean(AMC_API_KEY_UI_LOGINSHOWAPPNAME, m_bLoginShowAppName);

    if (!m_sPanelResourceName.empty()) {
        auto pPanelResource = m_pCoreResourcePackage->findEntryByName(m_sPanelResourceName, true);
        writer.addString(AMC_API_KEY_UI_LOGINPANELUUID, pPanelResource->getUUID());
    }
    if (!m_sDarkPanelResourceName.empty()) {
        auto pDarkPanelResource = m_pCoreResourcePackage->findEntryByName(m_sDarkPanelResourceName, true);
        writer.addString(AMC_API_KEY_UI_DARKLOGINPANELUUID, pDarkPanelResource->getUUID());
    }

    writer.addString(AMC_API_KEY_UI_DEFAULTTHEME, m_sDefaultTheme);

    auto writeColorMap = [&writer](const std::map<std::string, uint32_t>& colorMap, const std::string& sKey)
    {
        CJSONWriterObject colorsObject(writer);
        for (auto color : colorMap) {
            std::stringstream sColorStream;
            uint32_t nRed = color.second & 0xff;
            uint32_t nGreen = (color.second >> 8) & 0xff;
            uint32_t nBlue = (color.second >> 16) & 0xff;

            sColorStream << "#" << std::setfill('0') << std::setw(2) << std::hex << nRed << std::setfill('0') << std::setw(2) << std::hex << nGreen << std::setfill('0') << std::setw(2) << std::hex << nBlue;

            colorsObject.addString(color.first, sColorStream.str());
        }
        writer.addObject(sKey, colorsObject);
    };

    writeColorMap(m_Colors, AMC_API_KEY_UI_COLORS);

    if (!m_DarkColors.empty())
        writeColorMap(m_DarkColors, AMC_API_KEY_UI_DARKCOLORS);

}

/////////////////////////////////////////////////////////////////////////////////////
// New UI Frontend System
/////////////////////////////////////////////////////////////////////////////////////
void CUIHandler::frontendWriteStatusToJSON(CJSONWriter& writer, CAPIAuth* pAuth, const std::set<std::string>* pActivePageNames, const std::set<std::string>* pActiveDialogNames, const sUIFrontendBuildEpoch& epoch)
{
    LibMCAssertNotNull(pAuth);

    auto pFrontendState = pAuth->getFrontendState().get();
    LibMCAssertNotNull(pFrontendState);

    pFrontendState->setSessionIdentity(pAuth->getSessionUUID(), pAuth->getUserInformation(), m_pUISystemState->getAccessControl());

    auto pStateMachineData = m_pUISystemState->getStateMachineData().get ();

    CJSONWriterArray menuItems(writer);
    for (auto iter : m_MenuItems) {
        CJSONWriterObject menuItem(writer);
        menuItem.addString(AMC_API_KEY_UI_ID, iter->getID());
        menuItem.addString(AMC_API_KEY_UI_UUID, iter->getUUID());
        menuItem.addString(AMC_API_KEY_UI_ICON, iter->getIcon());
        menuItem.addString(AMC_API_KEY_UI_CAPTION, iter->getCaption());
        menuItem.addString(AMC_API_KEY_UI_DESCRIPTION, iter->getDescription());
        menuItem.addString(AMC_API_KEY_UI_TARGETPAGE, iter->getPageName());
        menuItem.addString(AMC_API_KEY_UI_EVENTNAME, iter->getEventName());
        menuItem.addBool(AMC_API_KEY_UI_VISIBLE, iter->getVisibleExpression().evaluateBoolValue(pStateMachineData, pFrontendState));
        menuItems.addObject(menuItem);
    }
    writer.addArray(AMC_API_KEY_UI_MENUITEMS, menuItems);

    CJSONWriterArray toolbarItems(writer);
    for (auto iter : m_ToolbarItems) {
        CJSONWriterObject toolbarItem(writer);
        toolbarItem.addString(AMC_API_KEY_UI_ID, iter->getID());
        toolbarItem.addString(AMC_API_KEY_UI_UUID, iter->getUUID());
        toolbarItem.addString(AMC_API_KEY_UI_ICON, iter->getIcon());
        toolbarItem.addString(AMC_API_KEY_UI_CAPTION, iter->getCaption());
        toolbarItem.addString(AMC_API_KEY_UI_TARGETPAGE, iter->getPageName());
        toolbarItem.addString(AMC_API_KEY_UI_EVENTNAME, iter->getEventName());
        toolbarItem.addBool(AMC_API_KEY_UI_VISIBLE, iter->getVisibleExpression().evaluateBoolValue(pStateMachineData, pFrontendState));
        toolbarItems.addObject(toolbarItem);
    }
    writer.addArray(AMC_API_KEY_UI_TOOLBARITEMS, toolbarItems);

    auto isActiveName = [](const std::set<std::string>* pActiveNames, const std::string& sName) -> bool {
        return (pActiveNames != nullptr) && (pActiveNames->find(sName) != pActiveNames->end());
    };
    bool bWriteAllModules = (pActivePageNames == nullptr);

    CJSONWriterArray pages(writer);
    for (auto iter : m_Pages) {
        CJSONWriterObject pageObject(writer);

        bool bWriteModules = bWriteAllModules || isActiveName(pActivePageNames, iter.first);
        iter.second->frontendWritePageStatusToJSON(writer, pageObject, pFrontendState, pStateMachineData, bWriteModules, epoch);

        pages.addObject(pageObject);
    }
    writer.addArray(AMC_API_KEY_UI_PAGES, pages);

    CJSONWriterArray custompages(writer);
    for (auto iter : m_CustomPages) {
        CJSONWriterObject custompage(writer);
        custompage.addString(AMC_API_KEY_UI_COMPONENTNAME, iter.second->getComponentName());
        bool bWriteModules = bWriteAllModules || isActiveName(pActivePageNames, iter.first);
        iter.second->frontendWritePageStatusToJSON(writer, custompage, pFrontendState, pStateMachineData, bWriteModules, epoch);
        custompages.addObject(custompage);
    }
    writer.addArray(AMC_API_KEY_UI_CUSTOMPAGES, custompages);

    CJSONWriterArray dialogs(writer);
    for (auto iter : m_Dialogs) {
        CJSONWriterObject dialog(writer);
        dialog.addString(AMC_API_KEY_UI_DIALOGTITLE, iter.second->getTitle());

        // "active" is only emitted for server-driven dialogs, so the client leaves
        // event-driven dialogs alone and follows the server for the others. Both flags are
        // members of the dialog object, so the frontend snapshot diff carries their changes.
        auto& activeExpression = iter.second->getActiveExpression();
        if (!activeExpression.isEmpty(pStateMachineData, pFrontendState))
            dialog.addBool(AMC_API_KEY_UI_DIALOGACTIVE, activeExpression.evaluateBoolValue(pStateMachineData, pFrontendState));
        dialog.addBool(AMC_API_KEY_UI_DIALOGCLOSABLE, iter.second->getClosableExpression().evaluateBoolValue(pStateMachineData, pFrontendState));

        bool bWriteModules = bWriteAllModules || isActiveName(pActiveDialogNames, iter.first);
        iter.second->frontendWritePageStatusToJSON(writer, dialog, pFrontendState, pStateMachineData, bWriteModules, epoch);
        dialogs.addObject(dialog);
    }
    writer.addArray(AMC_API_KEY_UI_DIALOGS, dialogs);

}

void CUIHandler::frontendWriteParameterListToJSON(CJSONWriter& writer, CAPIAuth* pAuth, const std::string& sItemUUID, bool bValuesOnly, const std::string& sKnownDefinitionHash, const std::string& sKnownValuesHash, const std::string& sRowIndices)
{
    LibMCAssertNotNull(pAuth);

    auto pFrontendState = pAuth->getFrontendState().get();
    LibMCAssertNotNull(pFrontendState);

    pFrontendState->setSessionIdentity(pAuth->getSessionUUID(), pAuth->getUserInformation(), m_pUISystemState->getAccessControl());

    auto pStateMachineData = m_pUISystemState->getStateMachineData().get();

    // Unknown items, other item types and items on hidden pages are reported identically.
    auto pPage = findPageOfModuleItem(sItemUUID);
    if ((pPage.get() == nullptr) || (!pPage->isVisible(pFrontendState, pStateMachineData)))
        throw ELibMCCustomException(LIBMC_ERROR_MODULEITEMNOTFOUND, sItemUUID);

    auto pParameterList = std::dynamic_pointer_cast<CUIModule_ContentParameterList>(pPage->findModuleItemByUUID(sItemUUID));
    if (pParameterList.get() == nullptr)
        throw ELibMCCustomException(LIBMC_ERROR_MODULEITEMNOTFOUND, sItemUUID);

    if (bValuesOnly)
        pParameterList->writeValuesToJSON(writer, sKnownDefinitionHash, sKnownValuesHash, sRowIndices);
    else
        pParameterList->writeDefinitionToJSON(writer);
}

PUIFrontendDefinition CUIHandler::getFrontendDefinition()
{
    return m_pFrontendDefinition;
}
