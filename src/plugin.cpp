// Copyright 2025 Arhythmetic Units
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

#include "plugin.hpp"

rack::Plugin* pluginInstance = nullptr;

void init(rack::Plugin* instance) {
    pluginInstance = instance;
    instance->addModel(modelPascal);
    instance->addModel(modelHertz);
    instance->addModel(modelWeber);
    instance->addModel(modelKirchhoff);
    instance->addModel(modelAmpere);
    instance->addModel(modelFarad);
    instance->addModel(modelRadian);
    instance->addModel(modelCoulomb);
    instance->addModel(modelVolt);
    instance->addModel(modelHenry);
    instance->addModel(modelPascalManual);
    instance->addModel(modelHertzManual);
    instance->addModel(modelWeberManual);
    instance->addModel(modelKirchhoffManual);
    instance->addModel(modelAmpereManual);
    instance->addModel(modelFaradManual);
    instance->addModel(modelRadianManual);
    instance->addModel(modelCoulombManual);
    instance->addModel(modelVoltManual);
    instance->addModel(modelHenryManual);
}
